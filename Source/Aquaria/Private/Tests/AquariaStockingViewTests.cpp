// M21 panel content tests: the encyclopedia's buy buttons and stocking fact, and the fish
// detail's rehome button. Pure functions of content, progression, funds and tank state (no
// widgets); the widgets are tested in AquariaHudTests and the buying itself in AquariaWorldTests.

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCycling.h"
#include "AquariaEconomy.h"
#include "AquariaObjectiveState.h"
#include "AquariaSimTuning.h"
#include "AquariaSimUnits.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "UI/AquariaEncyclopediaView.h"
#include "UI/AquariaFishView.h"

namespace AquariaStockingViewTest
{
	const FAquariaFishFact* FindFact(const TArray<FAquariaFishFact>& Facts, const TCHAR* Label)
	{
		return Facts.FindByPredicate([Label](const FAquariaFishFact& Fact) { return Fact.Label.ToString() == Label; });
	}

	const FAquariaSpeciesEntryView* FindEntry(const FAquariaEncyclopediaView& View, const UAquariaSpeciesDefinition& Species)
	{
		return View.Entries.FindByPredicate([&Species](const FAquariaSpeciesEntryView& Entry) { return Entry.SpeciesId == Species.SpeciesId; });
	}

	void AddFish(FAquariaTankState& Tank, int32 Count, FName SpeciesId, double BodyMassG = 0.4)
	{
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, FGuid(2, 0, Tank.Fish.Num(), 1), SpeciesId, BodyMassG, 0.2);
		}
	}

	/** A running filter with one medium of Capacity mg N a day, its bacteria at Maturity, and the water's oxygen at 8 mg/L. */
	FAquariaFilterState& AddFilter(FAquariaTankState& Tank, double Capacity, double Maturity)
	{
		FAquariaFilterState& Filter = Tank.Filters.AddDefaulted_GetRef();
		Filter.CurrentFlowLph = 650.0;
		FAquariaMediaSlotState& Slot = Filter.MediaSlots.AddDefaulted_GetRef();
		Slot.BioCapacityMgNPerDay = Capacity;
		Slot.AobMaturity = Maturity;
		Slot.NobMaturity = Maturity;
		Tank.Water.DissolvedOxygenMg = 8.0 * Tank.Water.VolumeL;
		return Filter;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEncyclopediaBuyTest, "Aquaria.UI.Panels.EncyclopediaBuy", AquariaTest::Flags)

bool FAquariaEncyclopediaBuyTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStockingViewTest;
	const AquariaTest::FTestObjectives Objectives;
	FAquariaProgressionState Progression;
	const FAquariaSimTuning Tuning;
	FAquariaEconomyState Economy;
	Economy.Funds = 10.0;

	// A schooling tetra at 3 coins, a free loach that asks for reputation 30 (the player's best is
	// 20), a free cold-water goldie, and a giant (70 cm, kept in pairs) at 50 coins.
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	Tetra->PriceCoins = 3;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Loach = AquariaTest::MakeSpecies(TEXT("species.test_loach"), 8.0, 5.0, 0.0, 0.3);
	Loach->CommonName = FText::FromString(TEXT("Loach"));
	Loach->Unlock.MinReputation = 30.0;
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Goldie = AquariaTest::MakeSpecies(TEXT("species.test_goldie"), 6.0, 4.0, 0.5, 1.0);
	Goldie->CommonName = FText::FromString(TEXT("Goldie"));
	Goldie->Sim.TemperatureC = FAquariaToleranceRange(10.0, 20.0, 16.0);
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Giant = AquariaTest::MakeSpecies(TEXT("species.test_giant"), 70.0, 500.0, 0.2, 0.8);
	Giant->CommonName = FText::FromString(TEXT("Giant"));
	Giant->SocialGroupMinimum = 2;
	Giant->PriceCoins = 50;

	// 200 L at 25 °C: the rule of thumb carries 200 x 0.67 = 134 cm of adult fish. Two tetras (7 cm) live here.
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	AddFish(Tank, 2, Tetra->SpeciesId);
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });
	// Bacteria that take the waste of any fish here, even a pair of giants (M33): only the stocking
	// decides below (EncyclopediaBacteria tests the bacteria).
	AddFilter(Tank, 10000.0, 1.0);

	FAquariaEncyclopediaViewInput Input;
	Input.Species = { Tetra.Get(), Loach.Get(), Goldie.Get(), Giant.Get() };
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Economy = &Economy;
	FAquariaEncyclopediaView View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("The notes say how stocking is judged"), View.Notes.ContainsByPredicate([](const FText& Note) { return Note.ToString().Contains(TEXT("about 0.67 cm of adult fish per litre")); }));

	// The tetra: one more, and the four that complete its group.
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Tetra);
		if (!TestTrue(TEXT("The tetra is listed with two buy buttons"), Entry && Entry->Buys.Num() == 2))
		{
			return false;
		}
		const FAquariaFishFact* Stocking = FindFact(Entry->FitFacts, TEXT("Stocking"));
		TestTrue(FString::Printf(TEXT("Its stocking fact: 7 of 134 cm now, 10.5 with one more (%s)"), Stocking ? *Stocking->Value.ToString() : TEXT("missing")),
			Stocking && Stocking->Value.ToString() == TEXT("5% stocked now, 8% with one more") && Stocking->Band == EAquariaWaterBand::Safe);
		TestEqual(TEXT("Its price"), Entry->PriceLine.ToString(), FString(TEXT("3 coins a fish")));
		const FAquariaSpeciesBuyView& One = Entry->Buys[0];
		TestTrue(TEXT("Buy one: priced, enabled, no confirmation"), One.Count == 1 && One.Label.ToString() == TEXT("Buy one (3 coins)") && One.bEnabled && !One.bNeedsConfirmation);
		TestEqual(TEXT("...saying what it does"), One.Tooltip.ToString(), FString(TEXT("Adds 1 tetra to this aquarium, which would then be 8% stocked. Costs 3 coins.")));
		const FAquariaSpeciesBuyView& Group = Entry->Buys[1];
		TestTrue(TEXT("Buy four to complete the group of six"), Group.Count == 4 && Group.Label.ToString() == TEXT("Buy 4 for a group (12 coins)") && Group.Price.Coins == 12.0);
		TestTrue(FString::Printf(TEXT("...not with 10 coins (%s)"), *Group.Tooltip.ToString()),
			!Group.bEnabled && !Group.Price.bAffordable && Group.Tooltip.ToString().EndsWith(TEXT("16% stocked. Costs 12 coins: you have 10 coins.")));
	}
	// The locked loach: offered, but not to buy.
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Loach);
		TestTrue(TEXT("A species kept alone has one buy button"), Entry && Entry->Buys.Num() == 1 && Entry->PriceLine.ToString() == TEXT("Free"));
		if (Entry && Entry->Buys.Num() == 1)
		{
			const FAquariaSpeciesBuyView& One = Entry->Buys[0];
			TestTrue(FString::Printf(TEXT("A locked one says so and is disabled (%s | %s)"), *One.Label.ToString(), *One.Tooltip.ToString()),
				!One.bEnabled && One.Label.ToString() == TEXT("Buy one (locked)")
				&& One.Tooltip.ToString().StartsWith(TEXT("Unlocks at reputation 30 (your best so far: 20).\nAdds 1 loach")));
		}
	}
	// The cold-water goldie: it can be bought, after a confirmation.
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Goldie);
		TestTrue(TEXT("An unsuitable species asks for confirmation, saying why"), Entry && Entry->Fit == EAquariaWaterBand::Danger && Entry->Buys.Num() == 1
			&& Entry->Buys[0].bEnabled && Entry->Buys[0].bNeedsConfirmation && Entry->Buys[0].Tooltip.ToString().Contains(TEXT("This species is unsuitable for this aquarium now"))
			&& !Entry->Buys[0].Tooltip.ToString().Contains(TEXT("overstocks")));
	}
	// The giant: one fits; a pair overstocks.
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Giant);
		if (!TestTrue(TEXT("The giant: one, or a pair"), Entry && Entry->Buys.Num() == 2 && Entry->Buys[1].Count == 2))
		{
			return false;
		}
		TestTrue(TEXT("One more (77 of 134 cm) suits"), Entry->Fit == EAquariaWaterBand::Safe && !Entry->Buys[0].bNeedsConfirmation
			&& Entry->Buys[0].Tooltip.ToString().Contains(TEXT("57% stocked")));
		TestTrue(FString::Printf(TEXT("A pair (147 of 134 cm) overstocks: past 100%%, confirmed first (%s)"), *Entry->Buys[1].Tooltip.ToString()),
			Entry->Buys[1].bNeedsConfirmation && Entry->Buys[1].Tooltip.ToString().Contains(TEXT("110% stocked"))
			&& Entry->Buys[1].Tooltip.ToString().Contains(TEXT("That overstocks it")) && !Entry->Buys[1].Tooltip.ToString().Contains(TEXT("unsuitable")));
		TestTrue(TEXT("Neither with 10 coins"), !Entry->Buys[0].bEnabled && !Entry->Buys[1].bEnabled);
	}
	Input.Economy = nullptr;
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("Funds not known: all affordable"), FindEntry(View, *Giant)->Buys[1].bEnabled && FindEntry(View, *Tetra)->Buys[1].bEnabled);
	// After the review: a valid price times the count can pass what one purchase may cost.
	Giant->PriceCoins = 600000;
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(FString::Printf(TEXT("A pair at 600,000 each is more than one purchase can cost (%s)"), *FindEntry(View, *Giant)->Buys[1].Tooltip.ToString()),
		FindEntry(View, *Giant)->Buys[0].bEnabled && !FindEntry(View, *Giant)->Buys[1].bEnabled
		&& FindEntry(View, *Giant)->Buys[1].Tooltip.ToString().StartsWith(TEXT("That costs more than one purchase can (1,000,000 coins at most): buy fewer.")));
	Giant->PriceCoins = 50;
	Economy.Funds = 1000.0;
	Input.Economy = &Economy;

	// An overstocked tank: 42 tetras (147 cm). Every species is unsuitable now, and buying one more asks first.
	AddFish(Tank, 40, Tetra->SpeciesId);
	View = AquariaEncyclopediaView::Build(Input);
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Tetra);
		const FAquariaFishFact* Stocking = Entry ? FindFact(Entry->FitFacts, TEXT("Stocking")) : nullptr;
		TestTrue(FString::Printf(TEXT("Overstocked: said past 100%% (%s)"), Stocking ? *Stocking->Value.ToString() : TEXT("missing")),
			Stocking && Stocking->Value.ToString() == TEXT("110% stocked now, 112% with one more") && Stocking->Band == EAquariaWaterBand::Danger);
		TestTrue(TEXT("...the tetra is unsuitable now, for the stocking alone"), Entry && Entry->Fit == EAquariaWaterBand::Danger && Entry->Buys.Num() == 1
			&& Entry->Buys[0].bNeedsConfirmation && Entry->Buys[0].Tooltip.ToString().Contains(TEXT("That overstocks it"))
			&& !Entry->Buys[0].Tooltip.ToString().Contains(TEXT("unsuitable")));
		FAquariaEncyclopediaFilter Suits;
		Suits.bSuitsTankOnly = true;
		FAquariaEncyclopediaViewInput Filtered = Input;
		Filtered.Filter = Suits;
		TestEqual(TEXT("...so none suits it"), AquariaEncyclopediaView::Build(Filtered).Entries.Num(), 0);
	}

	// Room: 64 fish at most, the dead counted until taken out.
	AddFish(Tank, 20, Tetra->SpeciesId);
	FAquariaDeadFish& Dead = Tank.DeadFish.AddDefaulted_GetRef();
	Dead.FishId = FGuid(3, 0, 0, 1);
	Dead.SpeciesId = Tetra->SpeciesId;
	Dead.BodyMassG = 0.4;
	View = AquariaEncyclopediaView::Build(Input);
	{
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Giant);
		TestTrue(FString::Printf(TEXT("62 living and 1 dead: room for one, not a pair (%s)"), Entry && Entry->Buys.Num() == 2 ? *Entry->Buys[1].Tooltip.ToString() : TEXT("missing")),
			Entry && Entry->Buys.Num() == 2 && Entry->Buys[0].bEnabled && !Entry->Buys[1].bEnabled
			&& Entry->Buys[1].Tooltip.ToString().StartsWith(TEXT("This aquarium holds at most 64 fish, living and dead: it has room for 1 more.")));
	}
	AddFish(Tank, 1, Tetra->SpeciesId);
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("64: full"), !FindEntry(View, *Goldie)->Buys[0].bEnabled
		&& FindEntry(View, *Goldie)->Buys[0].Tooltip.ToString() == TEXT("This aquarium holds at most 64 fish, living and dead, and is full."));
	TestEqual(TEXT("The reason the tank gives too"), AquariaEncyclopediaView::NoRoomReason(2).ToString(), FString(TEXT("This aquarium holds at most 64 fish, living and dead: it has room for 2 more.")));

	// No capacity to judge (no water): no stocking fact, and the buy says only what it adds.
	FAquariaTankState Dry = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 5), 200.0, 25.0, 7.0, 2.0);
	Dry.Water.VolumeL = 0.0;
	Input.Tank = &Dry;
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("No water: no stocking fact"), !FindFact(FindEntry(View, *Tetra)->FitFacts, TEXT("Stocking"))
		&& FindEntry(View, *Tetra)->Buys[0].Tooltip.ToString().StartsWith(TEXT("Adds 1 tetra to this aquarium.\n"))
		&& FindEntry(View, *Tetra)->Buys[0].Tooltip.ToString().EndsWith(TEXT("Costs 3 coins.")));
	// No tank: nothing to buy for.
	Input.Tank = nullptr;
	View = AquariaEncyclopediaView::Build(Input);
	TestTrue(TEXT("No tank: no buy buttons and no price line"), FindEntry(View, *Tetra)->Buys.IsEmpty() && FindEntry(View, *Tetra)->PriceLine.IsEmpty()
		&& !View.Notes.ContainsByPredicate([](const FText& Note) { return Note.ToString().Contains(TEXT("Stocking")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaEncyclopediaBacteriaTest, "Aquaria.UI.Panels.EncyclopediaBacteria", AquariaTest::Flags)

bool FAquariaEncyclopediaBacteriaTest::RunTest(const FString& Parameters)
{
	using namespace AquariaStockingViewTest;
	const AquariaTest::FTestObjectives Objectives;
	FAquariaProgressionState Progression;
	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;

	// A 1 g tetra (about 1 mg of nitrogen a day each) kept in sixes, for an empty 200 L tank with no
	// filter yet (empty, a tank needs the full 20 mg N a day of each group to count as cycled).
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 1.0, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	Tetra->SocialGroupMinimum = 6;
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });
	FAquariaEncyclopediaViewInput Input;
	Input.Species = { Tetra.Get() };
	Input.Progression = &Progression;
	Input.Objectives = Objectives.Catalog.Get();
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;

	FAquariaEncyclopediaView View;
	struct FSeen
	{
		EAquariaWaterBand Fit = EAquariaWaterBand::Safe;
		FString Fact;
		EAquariaWaterBand FactBand = EAquariaWaterBand::Safe;
		FString OneTip;
		bool bOneAsks = false;
		FString GroupTip;
		bool bGroupAsks = false;
	};
	auto See = [&]()
	{
		FSeen Seen;
		View = AquariaEncyclopediaView::Build(Input);
		const FAquariaSpeciesEntryView* Entry = FindEntry(View, *Tetra);
		if (!Entry || Entry->Buys.IsEmpty())
		{
			AddError(TEXT("The tetra is not listed with a buy button."));
			return Seen;
		}
		Seen.Fit = Entry->Fit;
		if (const FAquariaFishFact* Fact = FindFact(Entry->FitFacts, TEXT("Filter bacteria")))
		{
			Seen.Fact = Fact->Value.ToString();
			Seen.FactBand = Fact->Band;
		}
		Seen.OneTip = Entry->Buys[0].Tooltip.ToString();
		Seen.bOneAsks = Entry->Buys[0].bNeedsConfirmation;
		// The group's button, while the tetras here are fewer than their group.
		if (Entry->Buys.Num() > 1)
		{
			Seen.GroupTip = Entry->Buys[1].Tooltip.ToString();
			Seen.bGroupAsks = Entry->Buys[1].bNeedsConfirmation;
		}
		return Seen;
	};

	FSeen Seen = See();
	TestTrue(FString::Printf(TEXT("No media for bacteria: unsuitable, said (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("No filter media for bacteria"))
		&& Seen.FactBand == EAquariaWaterBand::Danger && Seen.Fit == EAquariaWaterBand::Danger);
	TestTrue(TEXT("...and a purchase asks first, saying why, not calling the species unsuitable"), Seen.bOneAsks && Seen.OneTip.Contains(TEXT("Its filter has no media for bacteria"))
		&& !Seen.OneTip.Contains(TEXT("This species is unsuitable")));

	// A filter of 100 mg N a day: each group needs 20 to count as cycled. 10 is half way.
	FAquariaFilterState& Filter = AddFilter(Tank, 100.0, 0.1);
	Seen = See();
	TestTrue(FString::Printf(TEXT("Still cycling: unsuitable, how far (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("Still cycling (50% of the way)")) && Seen.FactBand == EAquariaWaterBand::Danger && Seen.Fit == EAquariaWaterBand::Danger);
	TestTrue(FString::Printf(TEXT("...a purchase asks first (%s)"), *Seen.OneTip), Seen.bOneAsks && Seen.OneTip.Contains(TEXT("Its filter has not cycled yet (50% of the way)")));
	Filter.bPowered = false;
	Seen = See();
	TestTrue(FString::Printf(TEXT("...switched off, its filter is named instead (%s | %s)"), *Seen.Fact, *Seen.OneTip), Seen.Fact.StartsWith(TEXT("Its filter is not running"))
		&& Seen.bOneAsks && Seen.OneTip.Contains(TEXT("Its filter is not running")) && !Seen.OneTip.Contains(TEXT("not cycled")));
	Filter.bPowered = true;

	// Grown, but ammonia reads Caution: catching up.
	Filter.MediaSlots[0].AobMaturity = 0.5;
	Filter.MediaSlots[0].NobMaturity = 0.5;
	Tank.Water.AmmoniaMgN = 0.3 / AquariaUnits::NitrogenToAmmoniaNH3 * Tank.Water.VolumeL;
	Seen = See();
	TestTrue(FString::Printf(TEXT("Catching up: with care (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("Catching up with the waste")) && Seen.FactBand == EAquariaWaterBand::Caution
		&& Seen.Fit == EAquariaWaterBand::Caution);
	TestTrue(TEXT("...a purchase asks first"), Seen.bOneAsks && Seen.OneTip.Contains(TEXT("still catching up with the waste")));

	// Cycled: how many more the bacteria take, as AquariaCycling judges it.
	Tank.Water.AmmoniaMgN = 0.0;
	const FAquariaCycleStatus Cycle = AquariaCycling::Assess(Tank, Tuning, Guidance);
	const int32 Room = AquariaCycling::GetRoomForFish(Cycle, 1.0, Tuning);
	if (!TestTrue(FString::Printf(TEXT("50 mg N a day of each group take a handful of 1 g fish more (%d)"), Room), Cycle.IsCycled() && Room >= 5 && Room <= 30))
	{
		return false;
	}
	Seen = See();
	TestEqual(TEXT("Cycled: the fact says how many more"), Seen.Fact, FString::Printf(TEXT("Take the waste of about %d more of these now"), Room));
	TestTrue(TEXT("...suits"), Seen.FactBand == EAquariaWaterBand::Safe && !Seen.bOneAsks && !Seen.bGroupAsks && !Seen.OneTip.Contains(TEXT("bacteria")));

	// A group of more than they take asks first, saying how many they take.
	Tetra->SocialGroupMinimum = Room + 1;
	Seen = See();
	TestTrue(FString::Printf(TEXT("A group of %d, past the %d they take, asks first (%s)"), Room + 1, Room, *Seen.GroupTip), Seen.bGroupAsks && !Seen.bOneAsks
		&& Seen.GroupTip.Contains(FString::Printf(TEXT("Its bacteria take the waste of about %d more of these now: %d would raise ammonia and nitrite"), Room, Room + 1)));
	Tetra->SocialGroupMinimum = 6;

	// A fish whose waste is more than they take, in the empty tank: waiting would not grow them.
	Tetra->Sim.AdultBodyMassG = 100.0;
	Seen = See();
	TestTrue(FString::Printf(TEXT("Too large for them, empty: smaller fish first, or more food (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("Take less than one of these now"))
		&& Seen.Fact.Contains(TEXT("start with smaller fish")) && Seen.FactBand == EAquariaWaterBand::Caution && Seen.bOneAsks);
	Tetra->Sim.AdultBodyMassG = 1.0;

	// The filter stopped: its bacteria convert nothing, whatever they could.
	Filter.CurrentFlowLph = 0.0;
	Seen = See();
	TestTrue(FString::Printf(TEXT("A stopped filter is named, not a wait for growth (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("Its filter is not running"))
		&& Seen.FactBand == EAquariaWaterBand::Danger && Seen.bOneAsks && Seen.OneTip.Contains(TEXT("Its filter is not running")) && !Seen.OneTip.Contains(TEXT("take no more waste")));
	Filter.CurrentFlowLph = 650.0;

	// As many fish as they take: no more now.
	AddFish(Tank, Room, Tetra->SpeciesId, 1.0);
	Seen = See();
	TestTrue(FString::Printf(TEXT("Full: with care, wait for them to grow (%s)"), *Seen.Fact), Seen.Fact.StartsWith(TEXT("Take no more waste now"))
		&& Seen.FactBand == EAquariaWaterBand::Caution && Seen.bOneAsks && Seen.OneTip.Contains(TEXT("Its bacteria take no more waste now")));

	// A large, mature filter takes many.
	Filter.MediaSlots[0].BioCapacityMgNPerDay = 10000.0;
	Filter.MediaSlots[0].AobMaturity = 1.0;
	Filter.MediaSlots[0].NobMaturity = 1.0;
	Seen = See();
	TestEqual(TEXT("Many more"), Seen.Fact, FString(TEXT("Take the waste of many more of these now")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaFishRehomeViewTest, "Aquaria.UI.Panels.FishRehome", AquariaTest::Flags)

bool FAquariaFishRehomeViewTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UAquariaSpeciesDefinition> Tetra = AquariaTest::MakeSpecies(TEXT("species.test_tetra"), 3.5, 0.4, 0.4, 0.8);
	Tetra->CommonName = FText::FromString(TEXT("Tetra"));
	FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(FGuid(1, 2, 3, 4), 200.0, 25.0, 7.0, 2.0);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 1), Tetra->SpeciesId, 0.4, 0.2);
	FAquariaTankSimulator::AddFish(Tank, FGuid(1, 0, 0, 2), Tetra->SpeciesId, 0.4, 0.2);
	Tank.Fish[1].Health = 0.5;
	FAquariaTankSimulator::SetSpecies(Tank, { Tetra->MakeTankSpecies() });
	FAquariaDeadFish& Dead = Tank.DeadFish.AddDefaulted_GetRef();
	Dead.FishId = FGuid(1, 0, 0, 9);
	Dead.SpeciesId = Tetra->SpeciesId;
	Dead.BodyMassG = 0.4;
	Dead.RemainingMg = 50.0;

	const FAquariaSimTuning Tuning;
	const FAquariaWaterGuidance Guidance;
	FAquariaFishViewInput Input;
	Input.Tank = &Tank;
	Input.Tuning = &Tuning;
	Input.Guidance = &Guidance;
	Input.Species = { Tetra.Get() };
	const FAquariaFishDetailView Living = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 1));
	TestTrue(FString::Printf(TEXT("A living fish can be rehomed, for nothing back (%s)"), *Living.RehomeTip.ToString()), Living.bFound && Living.bCanRehome && Living.bRehomeEnabled
		&& Living.RehomeTip.ToString() == TEXT("Tetra 1 leaves this aquarium for good, for a new home elsewhere. You get no coins back."));
	// After the review: a sick fish is offered, but not until it is nursed back.
	const FAquariaFishDetailView Sick = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 2));
	TestTrue(FString::Printf(TEXT("A fish at half health cannot be rehomed yet, saying why (%s)"), *Sick.RehomeTip.ToString()), Sick.bCanRehome && !Sick.bRehomeEnabled
		&& Sick.RehomeTip.ToString() == TEXT("Tetra 2 is too weak to move: only a fish at 80% health or more can be rehomed. Nurse it back first."));
	const FAquariaFishDetailView DeadView = AquariaFishView::BuildDetail(Input, FGuid(1, 0, 0, 9));
	TestTrue(TEXT("A dead one cannot"), DeadView.bFound && DeadView.bDead && !DeadView.bCanRehome && !DeadView.bRehomeEnabled);
	TestFalse(TEXT("Nor can no fish"), AquariaFishView::BuildDetail(Input, FGuid()).bCanRehome);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
