// M4 save tests: the JSON layout (exact round trip, strict reading), migrations between layout
// versions, and the files on disk (atomic write, backup, damaged saves). M30: golden saves, real
// files of every older version (Aquaria.Save.GoldenFiles). The world-level save
// and load is tested in AquariaWorldTests (Aquaria.World.SaveAndLoad).

#include "AquariaTestHelpers.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AquariaCarbonate.h"
#include "AquariaSimIds.h"
#include "AquariaSimUnits.h"
#include "AquariaSimTuning.h"
#include "AquariaStateValidation.h"
#include "AquariaTankSimulator.h"
#include "AquariaTankState.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Save/AquariaSaveCodec.h"
#include "Save/AquariaSaveStorage.h"

namespace AquariaSaveTests
{
	/**
	 * A tank that has lived for two days: fed, partly changed, a medium rinsed, two of its three
	 * aquascape items growing plants, one trimmed, the third (driftwood) releasing tannins that its
	 * carbon takes up, its species in the table, and one fish dead (ten hours before the end, so its
	 * body is still rotting). Values with long fractions on purpose.
	 */
	FAquariaTankState MakeLivedInTank(const FGuid& TankId)
	{
		const TStrongObjectPtr<UAquariaFilterModelDefinition> Model = AquariaTest::MakeFilterModelWithCarbon();
		const FAquariaSimTuning Tuning;
		FAquariaTankState Tank = FAquariaTankSimulator::MakeTank(TankId, 226.8, 25.3, 7.1, 1.5);
		FAquariaFilterState& Filter = FAquariaTankSimulator::InstallFilter(Tank, Model->Spec, AquariaIds::Derive(TankId, TEXT("filter")));
		FAquariaTankSimulator::SetBacterialMaturity(Filter, 0.37, 0.19);
		// A cool room with a daily swing, and a heater that holds the water above it.
		Tank.Room.MeanTemperatureC = 21.0 + 1.0 / 3.0;
		Tank.Room.DailySwingC = 1.75;
		Tank.Room.WarmestHour = 15.5;
		Tank.HeatLossWPerK = FAquariaTankSimulator::GetHeatLossWPerK(120.0, 45.0, 47.0, Tuning) + 0.1 / 7.0;
		FAquariaHeaterSpec HeaterSpec;
		HeaterSpec.ModelId = TEXT("heater.test");
		HeaterSpec.PowerW = 150.0 + 1.0 / 3.0;
		HeaterSpec.ThermostatBandC = 0.4;
		// Short lives, so two days' use leaves each part plainly worn (M16).
		HeaterSpec.LifeHours = 500.0 + 1.0 / 3.0;
		FAquariaTankSimulator::InstallHeater(Tank, HeaterSpec, AquariaIds::Derive(TankId, TEXT("heater")), 25.25);
		// A light on a timer over midnight, and an air pump that runs while it is off.
		FAquariaLightSpec LightSpec;
		LightSpec.ModelId = TEXT("light.test");
		LightSpec.PowerW = 18.0 + 1.0 / 7.0;
		LightSpec.Intensity = 0.85 + 1.0 / 300.0;
		FAquariaTankSimulator::InstallLight(Tank, LightSpec, AquariaIds::Derive(TankId, TEXT("light")), 13.25, 1.5);
		FAquariaAirPumpSpec PumpSpec;
		PumpSpec.ModelId = TEXT("air_pump.test");
		PumpSpec.PowerW = 2.5 + 1.0 / 9.0;
		PumpSpec.AirflowLph = 90.0 + 1.0 / 3.0;
		PumpSpec.LifeHours = 300.0 + 1.0 / 7.0;
		FAquariaTankSimulator::InstallAirPump(Tank, PumpSpec, AquariaIds::Derive(TankId, TEXT("air_pump")), EAquariaAirPumpMode::LightsOff);
		// A feeder that feeds through the two days below, so its hopper and counts are not at their defaults.
		FAquariaFeederSpec FeederSpec;
		FeederSpec.ModelId = TEXT("feeder.test");
		FeederSpec.HopperCapacityMg = 5000.0 + 1.0 / 3.0;
		FeederSpec.MinPortionMg = 20.0 + 1.0 / 7.0;
		FeederSpec.MaxPortionMg = 400.0;
		FeederSpec.MaxFeedingsPerDay = 3;
		FeederSpec.LifeFeedings = 37;
		FAquariaTankSimulator::InstallFeeder(Tank, FeederSpec, AquariaIds::Derive(TankId, TEXT("feeder")), { 8.25, 19.0 + 1.0 / 3.0 }, 55.0 + 1.0 / 9.0, true);
		for (int32 Index = 0; Index < 7; ++Index)
		{
			FAquariaTankSimulator::AddFish(Tank, AquariaIds::Derive(TankId, TEXT("fish/species.test"), Index), TEXT("species.test"), 0.4 + 0.013 * Index, 0.3 + 0.07 * Index);
		}
		FAquariaPlantSpec PlantSpec;
		PlantSpec.FullDryMassMg = 1234.5;
		PlantSpec.MaxGrowthPerDay = 0.37;
		PlantSpec.LightHalfSaturation = 0.21;
		PlantSpec.NitrogenFraction = 0.031;
		PlantSpec.MinTemperatureC = 19.5;
		PlantSpec.MaxTemperatureC = 29.25;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FAquariaScapeItemState& Item = Tank.ScapeItems.AddDefaulted_GetRef();
			Item.ItemId = AquariaIds::Derive(TankId, TEXT("scape/scape.test"), Index);
			Item.DefinitionId = Index < 2 ? TEXT("scape.test_plant") : TEXT("scape.test");
			Item.PositionCm = FVector(3.1 * Index - 7.3, 11.7 - 13.9 * Index, 4.25 - 0.1 / 3.0);
			Item.YawDeg = 37.0 / 3.0 * Index;
			Item.Scale = 0.7 + 0.1 / 7.0 * Index;
		}
		Tank.ScapeItems[2].TanninRemainingMg = 4321.0 / 3.0;
		Tank.ScapeItems[2].TanninReleasePerDay = 0.03 + 1.0 / 700.0;
		FAquariaTankSimulator::AddPlant(Tank, Tank.ScapeItems[0].ItemId, PlantSpec, Tank.ScapeItems[0].Scale, 1.3);
		FAquariaTankSimulator::AddPlant(Tank, Tank.ScapeItems[1].ItemId, PlantSpec, Tank.ScapeItems[1].Scale, 0.5);
		// The second plant's item made smaller, so nitrogen is also recorded as removed with plants.
		Tank.ScapeItems[1].Scale *= 0.9;
		FAquariaTankSimulator::UpdatePlant(Tank, *Tank.FindPlant(Tank.ScapeItems[1].ItemId), PlantSpec, Tank.ScapeItems[1].Scale);
		FAquariaTankSpecies Species;
		Species.SpeciesId = TEXT("species.test");
		Species.Sim.AdultBodyMassG = 0.43;
		Species.Sim.TemperatureC = FAquariaToleranceRange(21.5, 27.25, 24.0 + 1.0 / 3.0);
		Species.Sim.Ph = FAquariaToleranceRange(6.1, 7.7, 6.9);
		// More than the tank holds, so every fish is somewhat stressed.
		Species.SocialGroupMinimum = 8;
		Species.AdultLengthCm = 3.7;
		Species.Aggression = 0.125;
		FAquariaTankSimulator::SetSpecies(Tank, { Species });
		for (int32 Step = 0; Step < 2 * 1440; ++Step)
		{
			if (Step % 480 == 0)
			{
				FAquariaTankSimulator::Feed(Tank, Tuning, 23.7);
			}
			if (Step == 2 * 1440 - 600)
			{
				// Dying: the next step kills it.
				Tank.Fish.Last().Stress = 1.0;
				Tank.Fish.Last().Health = 1.0e-6;
			}
			FAquariaTankSimulator::Step(Tank, Tuning, 60.0);
		}
		FAquariaTankSimulator::ApplyWaterChange(Tank, Tuning, 0.3);
		Tank.Fish[0].HarmCause = EAquariaStressor::Nitrite;
		const FAquariaFilterState& Installed = Tank.Filters[0];
		FAquariaTankSimulator::CleanMedia(Tank, Tuning, Installed.FilterId, Installed.MediaSlots[0].SlotId, EAquariaMediaCleaning::GentleRinseInTankWater);
		FAquariaTankSimulator::TrimPlant(Tank, Tuning, Tank.ScapeItems[0].ItemId);
		return Tank;
	}

	FAquariaSaveData MakeSave()
	{
		FAquariaSaveData Data;
		Data.SchemaVersion = AquariaSave::CurrentSchemaVersion;
		Data.SavedAtUtc = FDateTime(2026, 12, 5, 14, 30, 15, 250);
		Data.GameVersion = TEXT("0.0.1");
		Data.MapName = TEXT("/Game/Maps/Test");
		Data.TimeScale = 600.0;
		Data.bPaused = true;
		Data.AccumulatedSeconds = 17.123456789012345;
		Data.Tanks.Add(MakeLivedInTank(FGuid(0x11111111, 0x22222222, 0x33333333, 0x44444444)));
		Data.Tanks.Add(MakeLivedInTank(FGuid(0x55555555, 0x66666666, 0x77777777, 0x88888888)));
		// The second tank's filter is air-driven (a sponge filter), so the filter-type fields are not
		// all at their defaults.
		FAquariaFilterState& Sponge = Data.Tanks[1].Filters[0];
		Sponge.SurfaceAgitation = 0.5;
		Sponge.AirLiftWaterPerAir = 1.5;
		Sponge.DrivingAirLph = 123.25;
		Sponge.PumpLifeHours = 0.0;
		// ...and its equipment waits for its models' lives (as a version 11 save loads: M16).
		Data.Tanks[1].bLivesFromModels = true;
		// The economy (M17): a day under way, a paid day and two transactions, one for no tank.
		FAquariaCareTally& Care = Data.Tanks[0].Care;
		Care.Day = 3;
		Care.SampledSeconds = 3600.5;
		// The tank held fish for part of it (M23).
		Care.StockedSeconds = 3000.5;
		Care.WaterScoreSeconds = 3000.25;
		Care.FishScoreSeconds = 2000.125;
		Care.Deaths = 1;
		Data.Economy.Funds = 1234.5678901234567;
		Data.Economy.Reputation = 37.25;
		FAquariaCareDay& Day = Data.Economy.History.AddDefaulted_GetRef();
		Day.TankId = Data.Tanks[0].TankId;
		Day.Day = 2;
		Day.SampledSeconds = 86400.0;
		Day.StockedSeconds = 43200.25;
		Day.WaterScore = 0.75;
		Day.FishScore = 0.875;
		Day.Deaths = 1;
		Day.Care = 0.4921875;
		Day.ReputationFactor = 0.8725;
		Day.Income = 25.765625;
		FAquariaTransaction& Paid = Data.Economy.Transactions.AddDefaulted_GetRef();
		Paid.SimSeconds = 140400.0;
		Paid.Day = 3;
		Paid.Amount = 25.765625;
		Paid.TankId = Data.Tanks[0].TankId;
		Paid.Label = TEXT("Day 2's care");
		FAquariaTransaction& Own = Data.Economy.Transactions.AddDefaulted_GetRef();
		Own.SimSeconds = 140460.5;
		Own.Day = 3;
		Own.Kind = EAquariaTransactionKind::Supplies;
		Own.Amount = -4.5;
		Own.Label = TEXT("A \"quoted\" label");
		// Objectives (M19): one completed, one held a while, one watching a clogged filter after two good days.
		FAquariaObjectiveCompletion& Done = Data.Progression.Completed.AddDefaulted_GetRef();
		Done.ObjectiveId = TEXT("objective.test.cycle");
		Done.TankId = Data.Tanks[0].TankId;
		Done.SimSeconds = Data.Tanks[0].SimTimeSeconds - 7200.5;
		Done.Day = AquariaUnits::DayNumber(Done.SimSeconds);
		Done.RewardCoins = 75.0;
		Done.RewardReputation = 1.0 / 3.0;
		// The highest reputation reached (M20), above the reputation now.
		Data.Progression.PeakReputation = 61.0 + 1.0 / 3.0;
		// The second tank was bought for the room (M23).
		FAquariaBoughtTank& Bought = Data.BoughtTanks.AddDefaulted_GetRef();
		Bought.TankId = Data.Tanks[1].TankId;
		Bought.FormatId = TEXT("tank.test_cube");
		Bought.Slot = 2;
		FAquariaObjectiveStreak& Held = Data.Tanks[0].ObjectiveStreaks.AddDefaulted_GetRef();
		Held.ObjectiveId = TEXT("objective.test.steady");
		Held.HeldSeconds = 3600.0 + 1.0 / 7.0;
		FAquariaObjectiveStreak& Watching = Data.Tanks[0].ObjectiveStreaks.AddDefaulted_GetRef();
		Watching.ObjectiveId = TEXT("objective.test.clog");
		Watching.ClogFilterId = FGuid(0x55555555, 0x66666666, 0x77777777, 0x88888888);
		Watching.DaysInRow = 2;
		return Data;
	}

	bool AnyContains(const TArray<FString>& Messages, const TCHAR* Fragment)
	{
		return Messages.ContainsByPredicate([Fragment](const FString& Message) { return Message.Contains(Fragment); });
	}

	/** Reads the text of a save back into data (current layout, default migrations). */
	bool Decode(const FString& Text, FAquariaSaveData& OutData, TArray<FString>& OutErrors)
	{
		TArray<FString> Notes;
		return AquariaSaveCodec::FromJsonString(Text, FAquariaSaveMigrator::MakeDefault(), OutData, Notes, OutErrors);
	}

	/** Applies an edit to the save's JSON text (as a hand edit or a damaged file would) and decodes it. */
	bool DecodeEdited(const FAquariaSaveData& Data, TFunctionRef<void(FJsonObject&)> Edit, TArray<FString>& OutErrors)
	{
		const TSharedRef<FJsonObject> Root = AquariaSaveCodec::ToJson(Data);
		Edit(*Root);
		FAquariaSaveData Out;
		return AquariaSaveCodec::FromJson(*Root, Out, OutErrors);
	}

	FJsonObject& FirstTank(FJsonObject& Root)
	{
		return *Root.GetArrayField(TEXT("tanks"))[0]->AsObject();
	}

	/** Takes out what version 10 added (each filter's surface agitation and air drive), as a version 9 or older save holds no such fields. */
	void RemoveFilterTypeFields(FJsonObject& Tank)
	{
		for (const TSharedPtr<FJsonValue>& Filter : Tank.GetArrayField(TEXT("filters")))
		{
			for (const TCHAR* Field : { TEXT("surface_agitation"), TEXT("air_lift_water_per_air"), TEXT("driving_air_lph") })
			{
				Filter->AsObject()->RemoveField(Field);
			}
		}
	}

	/** Takes out what version 12 added (equipment wear), as a version 11 or older save holds no such fields. */
	void RemoveWearFields(FJsonObject& Tank)
	{
		Tank.RemoveField(TEXT("lives_from_models"));
		const auto RemoveFrom = [&Tank](const TCHAR* List, std::initializer_list<const TCHAR*> Fields)
		{
			const TArray<TSharedPtr<FJsonValue>>* Items = nullptr;
			if (Tank.TryGetArrayField(List, Items))
			{
				for (const TSharedPtr<FJsonValue>& Item : *Items)
				{
					for (const TCHAR* Field : Fields)
					{
						Item->AsObject()->RemoveField(Field);
					}
				}
			}
		};
		RemoveFrom(TEXT("filters"), { TEXT("pump_life_hours") });
		RemoveFrom(TEXT("heaters"), { TEXT("life_hours"), TEXT("condition") });
		RemoveFrom(TEXT("air_pumps"), { TEXT("life_hours"), TEXT("condition") });
		RemoveFrom(TEXT("feeders"), { TEXT("life_feedings"), TEXT("condition") });
	}

	/** Takes out what version 11 added (automatic feeders), as a version 10 or older save holds no such fields. */
	void RemoveFeederFields(FJsonObject& Tank)
	{
		Tank.RemoveField(TEXT("feeders_from_setup"));
		Tank.RemoveField(TEXT("feeders"));
	}

	/** Takes out what version 9 added (lights and air pumps), as a version 8 or older save holds no such fields. */
	void RemoveLightFields(FJsonObject& Tank)
	{
		for (const TCHAR* Field : { TEXT("lights_from_setup"), TEXT("lights"), TEXT("air_pumps_from_setup"), TEXT("air_pumps") })
		{
			Tank.RemoveField(Field);
		}
	}

	/** Takes out what version 8 added (the room, the heat loss and heaters), as a version 7 or older save holds no such fields. */
	void RemoveHeatFields(FJsonObject& Tank)
	{
		for (const TCHAR* Field : { TEXT("room"), TEXT("heat_loss_w_per_k"), TEXT("heaters_from_setup"), TEXT("heaters") })
		{
			Tank.RemoveField(Field);
		}
	}

	/**
	 * Takes out what version 7 added (dissolved organics, tannins, per-medium capture and chemical
	 * media), as a version 6 or older save holds no such fields.
	 */
	void RemoveOrganicsFields(FJsonObject& Tank)
	{
		Tank.GetObjectField(TEXT("water"))->RemoveField(TEXT("dissolved_organics_mg"));
		for (const TSharedPtr<FJsonValue>& Filter : Tank.GetArrayField(TEXT("filters")))
		{
			for (const TSharedPtr<FJsonValue>& Medium : Filter->AsObject()->GetArrayField(TEXT("media")))
			{
				for (const TCHAR* Field : { TEXT("capture_efficiency"), TEXT("chemical_target"), TEXT("chemical_efficiency"), TEXT("chemical_load") })
				{
					Medium->AsObject()->RemoveField(Field);
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Scape = nullptr;
		if (Tank.TryGetArrayField(TEXT("scape"), Scape))
		{
			for (const TSharedPtr<FJsonValue>& Item : *Scape)
			{
				Item->AsObject()->RemoveField(TEXT("tannin_remaining_mg"));
				Item->AsObject()->RemoveField(TEXT("tannin_release_per_day"));
			}
		}
	}

	/** Takes out what version 6 added (KH and dissolved carbon), as a version 5 or older save holds no such fields. */
	void RemoveCarbonateFields(FJsonObject& Tank)
	{
		Tank.GetObjectField(TEXT("water"))->RemoveField(TEXT("alkalinity_mg_caco3"));
		Tank.GetObjectField(TEXT("water"))->RemoveField(TEXT("inorganic_carbon_mg_co2"));
	}

	/** Takes out what version 5 added (fish health), as a version 4 or older save holds no such fields. */
	void RemoveHealthFields(FJsonObject& Tank)
	{
		Tank.RemoveField(TEXT("dead_fish"));
		Tank.RemoveField(TEXT("species"));
		for (const TSharedPtr<FJsonValue>& Fish : Tank.GetArrayField(TEXT("fish")))
		{
			Fish->AsObject()->RemoveField(TEXT("stress"));
			Fish->AsObject()->RemoveField(TEXT("health"));
			Fish->AsObject()->RemoveField(TEXT("harm_cause"));
		}
		Tank.GetObjectField(TEXT("ledger"))->RemoveField(TEXT("added_by_dead_fish_mg_n"));
		Tank.GetObjectField(TEXT("ledger"))->RemoveField(TEXT("removed_with_dead_fish_mg_n"));
	}

	/** Takes out what version 4 added (algae), as a version 3 or older save holds no such fields. */
	void RemoveAlgaeFields(FJsonObject& Tank)
	{
		Tank.RemoveField(TEXT("algae_film_mg"));
		Tank.RemoveField(TEXT("algae_film_n_mg_n"));
		Tank.GetObjectField(TEXT("water"))->RemoveField(TEXT("suspended_algae_mg"));
		Tank.GetObjectField(TEXT("water"))->RemoveField(TEXT("suspended_algae_n_mg_n"));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveRoundTripTest, "Aquaria.Save.Codec.RoundTripIsExact", AquariaTest::Flags)

bool FAquariaSaveRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSaveTests;
	const FAquariaSaveData Data = MakeSave();
	const FString Text = AquariaSaveCodec::ToJsonString(Data);
	TestTrue(TEXT("The save says what it is and its layout version"), Text.Contains(TEXT("\"format\": \"aquaria.save\"")) && Text.Contains(FString::Printf(TEXT("\"schema_version\": %d"), AquariaSave::CurrentSchemaVersion)));
	TestTrue(TEXT("Ids are written as GUID strings"), Text.Contains(TEXT("\"tank_id\": \"11111111-2222-2222-3333-333344444444\"")));
	TestTrue(TEXT("The process is written as a word"), Text.Contains(TEXT("\"process\": \"mechanical\"")));

	FAquariaSaveData Read;
	TArray<FString> Errors;
	if (!TestTrue(TEXT("The save reads back"), Decode(Text, Read, Errors)))
	{
		AddInfo(FString::Join(Errors, TEXT("\n")));
		return false;
	}
	TestEqual(TEXT("Writing what was read gives the same text: every field survived"), AquariaSaveCodec::ToJsonString(Read), Text);
	TestTrue(TEXT("Numbers survive to the last bit"), Read.AccumulatedSeconds == Data.AccumulatedSeconds
		&& Read.Tanks[0].Water.AmmoniaMgN == Data.Tanks[0].Water.AmmoniaMgN
		&& Read.Tanks[1].Filters[0].MediaSlots[1].NobMaturity == Data.Tanks[1].Filters[0].MediaSlots[1].NobMaturity
		&& Read.Tanks[0].Ledger.RetainedByFishMgN == Data.Tanks[0].Ledger.RetainedByFishMgN);
	TestTrue(TEXT("The header survives"), Read.SavedAtUtc == Data.SavedAtUtc && Read.GameVersion == Data.GameVersion && Read.MapName == Data.MapName
		&& Read.TimeScale == Data.TimeScale && Read.bPaused == Data.bPaused);
	TestTrue(TEXT("The economy survives (M17): funds, reputation, history, transactions and a day's tally"), Read.Economy.Funds == Data.Economy.Funds
		&& Read.Economy.Reputation == Data.Economy.Reputation && Read.Economy.History.Num() == 1 && Read.Economy.History[0].Income == Data.Economy.History[0].Income
		&& Read.Economy.History[0].TankId == Data.Economy.History[0].TankId && Read.Economy.Transactions.Num() == 2
		&& Read.Economy.Transactions[1].Kind == EAquariaTransactionKind::Supplies && !Read.Economy.Transactions[1].TankId.IsValid()
		&& Read.Economy.Transactions[1].Label == Data.Economy.Transactions[1].Label && Read.Tanks[0].Care.FishScoreSeconds == Data.Tanks[0].Care.FishScoreSeconds
		&& Read.Tanks[0].Care.Deaths == 1 && Read.Tanks[0].Care.StockedSeconds == Data.Tanks[0].Care.StockedSeconds
		&& Read.Economy.History[0].StockedSeconds == Data.Economy.History[0].StockedSeconds);
	TestTrue(TEXT("The progression survives (M19)"), Read.Progression.Completed.Num() == 1 && Read.Progression.Completed[0].ObjectiveId == Data.Progression.Completed[0].ObjectiveId
		&& Read.Progression.Completed[0].TankId == Data.Progression.Completed[0].TankId && Read.Progression.Completed[0].SimSeconds == Data.Progression.Completed[0].SimSeconds
		&& Read.Progression.Completed[0].Day == Data.Progression.Completed[0].Day && Read.Progression.Completed[0].RewardReputation == Data.Progression.Completed[0].RewardReputation);
	TestEqual(TEXT("...with the highest reputation reached (M20)"), Read.Progression.PeakReputation, Data.Progression.PeakReputation);
	TestTrue(TEXT("The bought tanks survive (M23): tank, format and slot"), Read.BoughtTanks == Data.BoughtTanks);
	TestTrue(TEXT("...and each tank's objective streaks, a watched filter's id and none"), Read.Tanks[0].ObjectiveStreaks.Num() == 2
		&& Read.Tanks[0].ObjectiveStreaks[0].HeldSeconds == Data.Tanks[0].ObjectiveStreaks[0].HeldSeconds && !Read.Tanks[0].ObjectiveStreaks[0].ClogFilterId.IsValid()
		&& Read.Tanks[0].ObjectiveStreaks[1].ClogFilterId == Data.Tanks[0].ObjectiveStreaks[1].ClogFilterId && Read.Tanks[0].ObjectiveStreaks[1].DaysInRow == 2
		&& Read.Tanks[1].ObjectiveStreaks.IsEmpty());
	TestTrue(TEXT("Each filter belongs to the tank it is saved in"), Read.Tanks[1].Filters[0].TankId == Read.Tanks[1].TankId);
	TestTrue(TEXT("Fish keep their ids and order"), Read.Tanks[0].Fish.Num() == 6 && Read.Tanks[0].Fish[3].FishId == Data.Tanks[0].Fish[3].FishId);
	TestTrue(TEXT("The aquascape survives exactly"), Read.Tanks[1].ScapeItems == Data.Tanks[1].ScapeItems && !Read.Tanks[1].bScapeFromSetup);
	if (TestEqual(TEXT("The feeder survives"), Read.Tanks[0].Feeders.Num(), 1))
	{
		const FAquariaFeederState& Original = Data.Tanks[0].Feeders[0];
		const FAquariaFeederState& Copy = Read.Tanks[0].Feeders[0];
		TestTrue(TEXT("...exactly, its schedule, hopper and counts included"), Copy.FeederId == Original.FeederId && Copy.FeedingHours == Original.FeedingHours
			&& Copy.FoodInHopperMg == Original.FoodInHopperMg && Copy.FeedingsGiven == Original.FeedingsGiven && Copy.FeedingsGiven > 0 && Copy.PortionMg == Original.PortionMg);
		TestTrue(TEXT("...its drum's life and wear included"), Copy.LifeFeedings == 37 && Copy.Condition == Original.Condition && Original.Condition < 1.0);
	}
	if (TestEqual(TEXT("Every plant survives"), Read.Tanks[0].Plants.Num(), 2))
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const FAquariaPlantState& Original = Data.Tanks[0].Plants[Index];
			const FAquariaPlantState& Copy = Read.Tanks[0].Plants[Index];
			TestTrue(FString::Printf(TEXT("Plant %d survives exactly, spec included"), Index), Copy.ItemId == Original.ItemId && Copy.Spec == Original.Spec
				&& Copy.FullDryMassMg == Original.FullDryMassMg && Copy.DryMassMg == Original.DryMassMg && Copy.NitrogenMgN == Original.NitrogenMgN
				&& Copy.PlantedAtSimSeconds == Original.PlantedAtSimSeconds);
		}
	}
	TestTrue(TEXT("The plant litter survives"), Data.Tanks[0].PlantLitterNMgN > 0.0
		&& Read.Tanks[0].PlantLitterMg == Data.Tanks[0].PlantLitterMg && Read.Tanks[0].PlantLitterNMgN == Data.Tanks[0].PlantLitterNMgN);
	TestTrue(TEXT("The algae on the glass and in the water survive"), Data.Tanks[0].AlgaeFilmNMgN > 0.0 && Data.Tanks[0].Water.SuspendedAlgaeNMgN > 0.0
		&& Read.Tanks[0].AlgaeFilmMg == Data.Tanks[0].AlgaeFilmMg && Read.Tanks[0].AlgaeFilmNMgN == Data.Tanks[0].AlgaeFilmNMgN
		&& Read.Tanks[0].Water.SuspendedAlgaeMg == Data.Tanks[0].Water.SuspendedAlgaeMg && Read.Tanks[0].Water.SuspendedAlgaeNMgN == Data.Tanks[0].Water.SuspendedAlgaeNMgN);
	const FAquariaMediaSlotState& SavedCarbon = Data.Tanks[0].Filters[0].MediaSlots[2];
	const FAquariaMediaSlotState& ReadCarbon = Read.Tanks[0].Filters[0].MediaSlots[2];
	TestTrue(TEXT("The dissolved organics, the tannins left and the carbon's load survive"), Data.Tanks[0].Water.DissolvedOrganicsMg > 0.0 && SavedCarbon.ChemicalLoad > 0.0
		&& Read.Tanks[0].Water.DissolvedOrganicsMg == Data.Tanks[0].Water.DissolvedOrganicsMg
		&& Read.Tanks[0].ScapeItems[2].TanninRemainingMg == Data.Tanks[0].ScapeItems[2].TanninRemainingMg
		&& Read.Tanks[0].ScapeItems[2].TanninReleasePerDay == Data.Tanks[0].ScapeItems[2].TanninReleasePerDay
		&& ReadCarbon.ChemicalLoad == SavedCarbon.ChemicalLoad && ReadCarbon.ChemicalTarget == EAquariaChemicalTarget::DissolvedOrganics
		&& ReadCarbon.ChemicalEfficiency == SavedCarbon.ChemicalEfficiency && ReadCarbon.CaptureEfficiency == SavedCarbon.CaptureEfficiency);
	TestTrue(TEXT("The chemical target is written as words"), Text.Contains(TEXT("\"chemical_target\": \"dissolved_organics\"")));
	if (TestTrue(TEXT("The lived-in tank has a heater that has run"), Data.Tanks[0].Heaters.Num() == 1 && Data.Tanks[0].Heaters[0].EnergyUsedWh > 0.0 && Data.Tanks[0].HeatLossWPerK > 0.0)
		&& TestEqual(TEXT("Every heater survives"), Read.Tanks[0].Heaters.Num(), 1))
	{
		const FAquariaHeaterState& Original = Data.Tanks[0].Heaters[0];
		const FAquariaHeaterState& Copy = Read.Tanks[0].Heaters[0];
		TestTrue(TEXT("...exactly, its model's values, switch and energy included"), Copy.HeaterId == Original.HeaterId && Copy.ModelId == Original.ModelId
			&& Copy.PowerW == Original.PowerW && Copy.MinSetpointC == Original.MinSetpointC && Copy.MaxSetpointC == Original.MaxSetpointC
			&& Copy.ThermostatBandC == Original.ThermostatBandC && Copy.SetpointC == Original.SetpointC && Copy.bPowered == Original.bPowered
			&& Copy.bHeating == Original.bHeating && Copy.EnergyUsedWh == Original.EnergyUsedWh && Copy.InstalledAtSimSeconds == Original.InstalledAtSimSeconds);
		TestTrue(TEXT("...its life and wear included"), Copy.LifeHours == Original.LifeHours && Copy.Condition == Original.Condition && Original.Condition < 1.0);
	}
	if (TestEqual(TEXT("Every air pump survives"), Read.Tanks[0].AirPumps.Num(), 1))
	{
		const FAquariaAirPumpState& Original = Data.Tanks[0].AirPumps[0];
		const FAquariaAirPumpState& Copy = Read.Tanks[0].AirPumps[0];
		TestTrue(TEXT("...with its life and wear"), Copy.LifeHours == Original.LifeHours && Copy.Condition == Original.Condition && Original.Condition < 1.0);
	}
	TestTrue(TEXT("Each filter's pump life and wear survive"), Read.Tanks[0].Filters[0].PumpLifeHours == Data.Tanks[0].Filters[0].PumpLifeHours
		&& Read.Tanks[0].Filters[0].PumpCondition == Data.Tanks[0].Filters[0].PumpCondition && Data.Tanks[0].Filters[0].PumpCondition < 1.0);
	TestTrue(TEXT("Whether a tank takes its parts' lives from their models survives"), !Read.Tanks[0].bLivesFromModels && Read.Tanks[1].bLivesFromModels);
	TestTrue(TEXT("The room and the heat loss survive exactly"), Read.Tanks[0].Room == Data.Tanks[0].Room && Read.Tanks[0].HeatLossWPerK == Data.Tanks[0].HeatLossWPerK
		&& !Read.Tanks[0].bHeatersFromSetup);
	const FAquariaNitrogenLedger& SavedLedger = Data.Tanks[0].Ledger;
	const FAquariaNitrogenLedger& ReadLedger = Read.Tanks[0].Ledger;
	TestTrue(TEXT("The fixture exercises every plant ledger entry"), SavedLedger.AddedWithPlantsMgN > 0.0 && SavedLedger.RemovedWithPlantsMgN > 0.0 && SavedLedger.RemovedByTrimmingMgN > 0.0);
	TestTrue(TEXT("The plant nitrogen in the ledger survives"), ReadLedger.AddedWithPlantsMgN == SavedLedger.AddedWithPlantsMgN
		&& ReadLedger.RemovedWithPlantsMgN == SavedLedger.RemovedWithPlantsMgN && ReadLedger.RemovedByTrimmingMgN == SavedLedger.RemovedByTrimmingMgN);
	TestTrue(TEXT("The dead fish's nitrogen in the ledger survives"), SavedLedger.AddedByDeadFishMgN > 0.0 && ReadLedger.AddedByDeadFishMgN == SavedLedger.AddedByDeadFishMgN
		&& ReadLedger.RemovedWithDeadFishMgN == SavedLedger.RemovedWithDeadFishMgN);
	if (TestEqual(TEXT("The dead fish, still rotting, survives"), Read.Tanks[0].DeadFish.Num(), 1) && Data.Tanks[0].DeadFish.Num() == 1)
	{
		const FAquariaDeadFish& Original = Data.Tanks[0].DeadFish[0];
		const FAquariaDeadFish& Copy = Read.Tanks[0].DeadFish[0];
		TestTrue(TEXT("...exactly, its cause included"), Copy.FishId == Original.FishId && Copy.SpeciesId == Original.SpeciesId && Copy.BodyMassG == Original.BodyMassG
			&& Copy.RemainingMg == Original.RemainingMg && Copy.NitrogenMgN == Original.NitrogenMgN && Copy.DiedAtSimSeconds == Original.DiedAtSimSeconds
			&& Copy.Cause == Original.Cause && Original.RemainingMg > 0.0);
	}
	TestTrue(TEXT("The species table survives exactly"), Read.Tanks[0].Species.Num() == 1 && Data.Tanks[0].Species.Num() == 1
		&& Read.Tanks[0].Species[0].Sim.TemperatureC.Preferred == Data.Tanks[0].Species[0].Sim.TemperatureC.Preferred
		&& Read.Tanks[0].Species[0].Sim.Ph.Min == Data.Tanks[0].Species[0].Sim.Ph.Min && Read.Tanks[0].Species[0].Aggression == Data.Tanks[0].Species[0].Aggression
		&& Read.Tanks[0].Species[0].SocialGroupMinimum == 8 && Read.Tanks[0].Species[0].AdultLengthCm == Data.Tanks[0].Species[0].AdultLengthCm);
	TestTrue(TEXT("Each fish's stress and health survive"), Read.Tanks[0].Fish.Num() == Data.Tanks[0].Fish.Num() && Data.Tanks[0].Fish[0].Stress > 0.0
		&& Read.Tanks[0].Fish[0].Stress == Data.Tanks[0].Fish[0].Stress && Read.Tanks[0].Fish[0].Health == Data.Tanks[0].Fish[0].Health);
	TestEqual(TEXT("...and what harms it"), Read.Tanks[0].Fish[0].HarmCause, EAquariaStressor::Nitrite);
	TestTrue(TEXT("The KH and the dissolved carbon survive to the last bit"), Data.Tanks[0].Water.AlkalinityMgCaCO3 > 0.0 && Data.Tanks[0].Water.InorganicCarbonMgCO2 > 0.0
		&& Read.Tanks[0].Water.AlkalinityMgCaCO3 == Data.Tanks[0].Water.AlkalinityMgCaCO3 && Read.Tanks[0].Water.InorganicCarbonMgCO2 == Data.Tanks[0].Water.InorganicCarbonMgCO2
		&& Read.Tanks[0].Water.Ph == Data.Tanks[0].Water.Ph);

	// The loaded state simulates on exactly as the original would.
	FAquariaTankState Original = Data.Tanks[0];
	FAquariaTankState Loaded = Read.Tanks[0];
	const FAquariaSimTuning Tuning;
	for (int32 Step = 0; Step < 720; ++Step)
	{
		FAquariaTankSimulator::Step(Original, Tuning, 60.0);
		FAquariaTankSimulator::Step(Loaded, Tuning, 60.0);
	}
	FAquariaSaveData After;
	After.Tanks = { Original };
	FAquariaSaveData AfterLoaded;
	AfterLoaded.Tanks = { Loaded };
	TestEqual(TEXT("Twelve more hours from the loaded state match twelve more hours from the original"), AquariaSaveCodec::ToJsonString(AfterLoaded), AquariaSaveCodec::ToJsonString(After));

	const FAquariaSaveSummary Summary = AquariaSaveCodec::Summarize(Read, TEXT("quick"), false);
	TestTrue(TEXT("The summary names the slot, time and tanks"), Summary.Slot == TEXT("quick") && Summary.TankCount == 2 && Summary.SimTimeSeconds == Read.Tanks[0].SimTimeSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveRejectsBadFilesTest, "Aquaria.Save.Codec.RejectsBadFiles", AquariaTest::Flags)

bool FAquariaSaveRejectsBadFilesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSaveTests;
	const FAquariaSaveData Data = MakeSave();
	TArray<FString> Errors;
	FAquariaSaveData Out;

	TestFalse(TEXT("Text that is not JSON is refused"), Decode(TEXT("{ \"format\": \"aquaria.save\", "), Out, Errors));
	TestTrue(TEXT("...saying it is not valid JSON"), AnyContains(Errors, TEXT("not valid JSON")));
	Errors.Reset();
	TestFalse(TEXT("Other JSON is not taken for a save"), Decode(TEXT("{ \"species\": [] }"), Out, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("this is not an AQUARIA save")));

	struct FCase
	{
		const TCHAR* Name;
		TFunction<void(FJsonObject&)> Edit;
		const TCHAR* Expected;
	};
	const FCase Cases[] = {
		{ TEXT("missing field"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->RemoveField(TEXT("ph")); }, TEXT("tanks[0].water.ph: is missing.") },
		{ TEXT("number as text"), [](FJsonObject& Root) { FirstTank(Root).SetStringField(TEXT("sim_time_seconds"), TEXT("12")); }, TEXT("tanks[0].sim_time_seconds: must be a number.") },
		{ TEXT("bad id"), [](FJsonObject& Root) { FirstTank(Root).SetStringField(TEXT("tank_id"), TEXT("not-an-id")); }, TEXT("is not an id") },
		{ TEXT("zero id"), [](FJsonObject& Root) { FirstTank(Root).SetStringField(TEXT("tank_id"), TEXT("00000000-0000-0000-0000-000000000000")); }, TEXT("tanks[0].tank_id") },
		{ TEXT("unknown process"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("filters"))[0]->AsObject()->GetArrayField(TEXT("media"))[0]->AsObject()->SetStringField(TEXT("process"), TEXT("magical"));
			}, TEXT("\"magical\" is not mechanical, biological or chemical") },
		{ TEXT("whole number with a fraction"), [](FJsonObject& Root) { FirstTank(Root).SetNumberField(TEXT("invalid_value_corrections"), 1.5); }, TEXT("must be a whole number") },
		{ TEXT("negative amount"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->SetNumberField(TEXT("nitrate_mg_n"), -4.0); }, TEXT("NitrateMgN must be a number of at least 0") },
		{ TEXT("missing KH"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->RemoveField(TEXT("alkalinity_mg_caco3")); }, TEXT("tanks[0].water.alkalinity_mg_caco3: is missing.") },
		{ TEXT("negative dissolved carbon"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->SetNumberField(TEXT("inorganic_carbon_mg_co2"), -1.0); }, TEXT("InorganicCarbonMgCO2 must be a number of at least 0") },
		{ TEXT("hunger out of range"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[0]->AsObject()->SetNumberField(TEXT("hunger"), 3.0); }, TEXT("Hunger must be within 0..1") },
		{ TEXT("unknown chemical target"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("filters"))[0]->AsObject()->GetArrayField(TEXT("media"))[2]->AsObject()->SetStringField(TEXT("chemical_target"), TEXT("phosphate"));
			}, TEXT("\"phosphate\" is not none, dissolved_organics or ammonia") },
		{ TEXT("missing dissolved organics"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->RemoveField(TEXT("dissolved_organics_mg")); }, TEXT("tanks[0].water.dissolved_organics_mg: is missing.") },
		{ TEXT("list that is not a list"), [](FJsonObject& Root) { FirstTank(Root).SetStringField(TEXT("fish"), TEXT("many")); }, TEXT("tanks[0].fish: must be a list.") },
		{ TEXT("item that is not an object"), [](FJsonObject& Root)
			{
				TArray<TSharedPtr<FJsonValue>> Fish = FirstTank(Root).GetArrayField(TEXT("fish"));
				Fish.Add(MakeShared<FJsonValueNumber>(4.0));
				FirstTank(Root).SetArrayField(TEXT("fish"), Fish);
			}, TEXT("tanks[0].fish[6]: must be an object.") },
		{ TEXT("id too long for a name"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("fish"))[0]->AsObject()->SetStringField(TEXT("species_id"), FString::ChrN(2000, TEXT('a')));
			}, TEXT("tanks[0].fish[0].species_id: is 2000 characters long") },
		{ TEXT("value error names the tank's place"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->SetNumberField(TEXT("temperature_c"), 80.0); }, TEXT("tanks[0]: Tank ") },
		{ TEXT("bad time scale"), [](FJsonObject& Root) { Root.GetObjectField(TEXT("clock"))->SetNumberField(TEXT("time_scale"), 0.0); }, TEXT("clock.time_scale: must be greater than 0") },
		{ TEXT("missing economy"), [](FJsonObject& Root) { Root.RemoveField(TEXT("economy")); }, TEXT("economy: is missing.") },
		{ TEXT("negative funds"), [](FJsonObject& Root) { Root.GetObjectField(TEXT("economy"))->SetNumberField(TEXT("funds"), -1.0); }, TEXT("Economy: Funds must be within 0..") },
		{ TEXT("reputation out of range"), [](FJsonObject& Root) { Root.GetObjectField(TEXT("economy"))->SetNumberField(TEXT("reputation"), 101.0); }, TEXT("Economy: Reputation must be within 0..100") },
		{ TEXT("unknown transaction kind"), [](FJsonObject& Root)
			{
				Root.GetObjectField(TEXT("economy"))->GetArrayField(TEXT("transactions"))[0]->AsObject()->SetStringField(TEXT("kind"), TEXT("lottery"));
			}, TEXT("\"lottery\" is not a transaction kind") },
		{ TEXT("missing progression"), [](FJsonObject& Root) { Root.RemoveField(TEXT("progression")); }, TEXT("progression: is missing.") },
		{ TEXT("missing bought tanks"), [](FJsonObject& Root) { Root.RemoveField(TEXT("bought_tanks")); }, TEXT("bought_tanks: is missing.") },
		{ TEXT("bought tank not saved"), [](FJsonObject& Root)
			{
				Root.GetArrayField(TEXT("bought_tanks"))[0]->AsObject()->SetStringField(TEXT("tank_id"), TEXT("99999999-2222-2222-3333-333344444444"));
			}, TEXT("is not one of the save's tanks.") },
		{ TEXT("bought tank without a format"), [](FJsonObject& Root) { Root.GetArrayField(TEXT("bought_tanks"))[0]->AsObject()->SetStringField(TEXT("format"), TEXT("")); }, TEXT("bought_tanks[0]: the format must be named.") },
		{ TEXT("bought tank in the room's own slot"), [](FJsonObject& Root) { Root.GetArrayField(TEXT("bought_tanks"))[0]->AsObject()->SetNumberField(TEXT("slot"), 0); }, TEXT("bought_tanks[0]: the slot must be within 1..3 (is 0).") },
		{ TEXT("bought tank past the room"), [](FJsonObject& Root) { Root.GetArrayField(TEXT("bought_tanks"))[0]->AsObject()->SetNumberField(TEXT("slot"), 4); }, TEXT("the slot must be within 1..3 (is 4).") },
		{ TEXT("bought tank listed twice"), [](FJsonObject& Root)
			{
				TArray<TSharedPtr<FJsonValue>> Bought = Root.GetArrayField(TEXT("bought_tanks"));
				const TSharedRef<FJsonObject> Again = MakeShared<FJsonObject>(*Bought[0]->AsObject());
				Again->SetNumberField(TEXT("slot"), 3);
				Bought.Add(MakeShared<FJsonValueObject>(Again));
				Root.SetArrayField(TEXT("bought_tanks"), Bought);
			}, TEXT("bought_tanks[1]: the tank is listed twice.") },
		{ TEXT("two bought tanks in one slot"), [](FJsonObject& Root)
			{
				TArray<TSharedPtr<FJsonValue>> Bought = Root.GetArrayField(TEXT("bought_tanks"));
				const TSharedRef<FJsonObject> Other = MakeShared<FJsonObject>(*Bought[0]->AsObject());
				Other->SetStringField(TEXT("tank_id"), FirstTank(Root).GetStringField(TEXT("tank_id")));
				Bought.Add(MakeShared<FJsonValueObject>(Other));
				Root.SetArrayField(TEXT("bought_tanks"), Bought);
			}, TEXT("bought_tanks[1]: another bought tank stands in its slot.") },
		{ TEXT("missing peak reputation"), [](FJsonObject& Root) { Root.GetObjectField(TEXT("progression"))->RemoveField(TEXT("peak_reputation")); }, TEXT("progression.peak_reputation: is missing") },
		{ TEXT("peak reputation out of range"), [](FJsonObject& Root) { Root.GetObjectField(TEXT("progression"))->SetNumberField(TEXT("peak_reputation"), 100.5); }, TEXT("Progression: PeakReputation must be within 0..100") },
		{ TEXT("objective completed twice"), [](FJsonObject& Root)
			{
				TArray<TSharedPtr<FJsonValue>> Completed = Root.GetObjectField(TEXT("progression"))->GetArrayField(TEXT("completed"));
				const TSharedPtr<FJsonValue> Again = Completed[0];
				Completed.Add(Again);
				Root.GetObjectField(TEXT("progression"))->SetArrayField(TEXT("completed"), Completed);
			}, TEXT("objective.test.cycle is completed twice") },
		{ TEXT("completion on the wrong day"), [](FJsonObject& Root)
			{
				Root.GetObjectField(TEXT("progression"))->GetArrayField(TEXT("completed"))[0]->AsObject()->SetNumberField(TEXT("day"), 40);
			}, TEXT("SimSeconds must be at least 0 and Day its game day") },
		{ TEXT("missing objective streaks"), [](FJsonObject& Root) { FirstTank(Root).RemoveField(TEXT("objective_streaks")); }, TEXT("tanks[0].objective_streaks: is missing.") },
		{ TEXT("objective held longer than its tank ran"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("objective_streaks"))[0]->AsObject()->SetNumberField(TEXT("held_seconds"), 1.0e9);
			}, TEXT("HeldSeconds must be within 0..") },
		{ TEXT("more care days in a row than have closed"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("objective_streaks"))[1]->AsObject()->SetNumberField(TEXT("days_in_row"), 3);
			}, TEXT("DaysInRow must be within 0..2") },
		{ TEXT("watched filter that is not an id"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("objective_streaks"))[1]->AsObject()->SetStringField(TEXT("clog_filter_id"), TEXT("sponge"));
			}, TEXT("tanks[0].objective_streaks[1].clog_filter_id: \"sponge\" is not an id") },
		{ TEXT("care tally over a day"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("care"))->SetNumberField(TEXT("sampled_seconds"), 90000.0); }, TEXT("the care tally's SampledSeconds must be within 0..32400, the time its day has had") },
		{ TEXT("care tally ahead of its tank"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("care"))->SetNumberField(TEXT("day"), 9); }, TEXT("the care tally's Day must be within 1..3, the tank's game day (is 9)") },
		{ TEXT("care score over its time"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("care"))->SetNumberField(TEXT("water_score_seconds"), 4000.0); }, TEXT("the care tally's score sums must be within") },
		{ TEXT("bad date"), [](FJsonObject& Root) { Root.SetStringField(TEXT("saved_at_utc"), TEXT("yesterday")); }, TEXT("is not an ISO 8601 date") },
		{ TEXT("other version"), [](FJsonObject& Root) { Root.SetNumberField(TEXT("schema_version"), AquariaSave::CurrentSchemaVersion + 1); }, TEXT("this reader expects") },
		{ TEXT("position that is not three numbers"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("scape"))[0]->AsObject()->SetArrayField(TEXT("position_cm"), { MakeShared<FJsonValueNumber>(1.0), MakeShared<FJsonValueNumber>(2.0) });
			}, TEXT("tanks[0].scape[0].position_cm: must be a list of three numbers.") },
		{ TEXT("aquascape item of size 0"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("scape"))[1]->AsObject()->SetNumberField(TEXT("scale"), 0.0); }, TEXT("Scale must be greater than 0") },
		{ TEXT("items while marked to come from the setup"), [](FJsonObject& Root) { FirstTank(Root).SetBoolField(TEXT("scape_from_setup"), true); }, TEXT("is marked to take its aquascape from its setup") },
		{ TEXT("plant of no aquascape item"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("plants"))[0]->AsObject()->SetStringField(TEXT("item_id"), TEXT("01234567-89ab-cdef-0123-456789abcdef"));
			}, TEXT("belongs to no aquascape item of this tank") },
		{ TEXT("two plants for one item"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Plants = FirstTank(Root).GetArrayField(TEXT("plants"));
				Plants[1]->AsObject()->SetStringField(TEXT("item_id"), Plants[0]->AsObject()->GetStringField(TEXT("item_id")));
			}, TEXT("Plant item id") },
		{ TEXT("plant with a bad spec"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("plants"))[0]->AsObject()->GetObjectField(TEXT("spec"))->SetNumberField(TEXT("min_temperature_c"), 35.0);
			}, TEXT("must not be above MaxTemperatureC") },
		{ TEXT("plant far larger than it grows"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("plants"))[0]->AsObject()->SetNumberField(TEXT("dry_mass_mg"), 1.0e9);
			}, TEXT("times its full-grown size") },
		{ TEXT("negative plant litter"), [](FJsonObject& Root) { FirstTank(Root).SetNumberField(TEXT("plant_litter_n_mg_n"), -1.0); }, TEXT("PlantLitterNMgN") },
		{ TEXT("a negative algae film"), [](FJsonObject& Root) { FirstTank(Root).SetNumberField(TEXT("algae_film_mg"), -1.0); }, TEXT("AlgaeFilmMg") },
		{ TEXT("negative floating algae"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("water"))->SetNumberField(TEXT("suspended_algae_n_mg_n"), -1.0); }, TEXT("SuspendedAlgaeNMgN") },
		{ TEXT("missing plant field"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("plants"))[1]->AsObject()->RemoveField(TEXT("nitrogen_mg_n")); }, TEXT("tanks[0].plants[1].nitrogen_mg_n") },
		{ TEXT("unknown cause of death"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("dead_fish"))[0]->AsObject()->SetStringField(TEXT("cause"), TEXT("boredom")); },
			TEXT("tanks[0].dead_fish[0].cause: \"boredom\" is not a known cause of death.") },
		{ TEXT("health above full"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[0]->AsObject()->SetNumberField(TEXT("health"), 1.5); }, TEXT("Health must be above 0 and at most 1") },
		{ TEXT("a living fish with no health left"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[0]->AsObject()->SetNumberField(TEXT("health"), 0.0); }, TEXT("Health must be above 0 and at most 1") },
		{ TEXT("stress out of range"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[0]->AsObject()->SetNumberField(TEXT("stress"), -0.5); }, TEXT("Stress") },
		{ TEXT("missing health"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[1]->AsObject()->RemoveField(TEXT("health")); }, TEXT("tanks[0].fish[1].health: is missing.") },
		{ TEXT("unknown harm cause"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("fish"))[1]->AsObject()->SetStringField(TEXT("harm_cause"), TEXT("gloom")); },
			TEXT("tanks[0].fish[1].harm_cause: \"gloom\" is not a known stressor.") },
		{ TEXT("dead fish that is also alive"), [](FJsonObject& Root)
			{
				FJsonObject& Tank = FirstTank(Root);
				Tank.GetArrayField(TEXT("dead_fish"))[0]->AsObject()->SetStringField(TEXT("fish_id"), Tank.GetArrayField(TEXT("fish"))[0]->AsObject()->GetStringField(TEXT("fish_id")));
			}, TEXT("dead fish 1") },
		{ TEXT("negative remains"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("dead_fish"))[0]->AsObject()->SetNumberField(TEXT("remaining_mg"), -1.0); }, TEXT("RemainingMg") },
		{ TEXT("species of too much aggression"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("species"))[0]->AsObject()->SetNumberField(TEXT("aggression"), 2.0); }, TEXT("Aggression must be within 0..1") },
		{ TEXT("species listed twice"), [](FJsonObject& Root)
			{
				TArray<TSharedPtr<FJsonValue>> Species = FirstTank(Root).GetArrayField(TEXT("species"));
				const TSharedPtr<FJsonValue> First = Species[0];
				Species.Add(First);
				FirstTank(Root).SetArrayField(TEXT("species"), Species);
			}, TEXT("The species is listed twice.") },
		{ TEXT("species range missing"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("species"))[0]->AsObject()->RemoveField(TEXT("ph")); }, TEXT("tanks[0].species[0].ph: is missing.") },
		{ TEXT("missing room"), [](FJsonObject& Root) { FirstTank(Root).RemoveField(TEXT("room")); }, TEXT("tanks[0].room: is missing.") },
		{ TEXT("room swinging too far"), [](FJsonObject& Root) { FirstTank(Root).GetObjectField(TEXT("room"))->SetNumberField(TEXT("daily_swing_c"), 25.0); }, TEXT("DailySwingC must be within 0..20") },
		{ TEXT("negative heat loss"), [](FJsonObject& Root) { FirstTank(Root).SetNumberField(TEXT("heat_loss_w_per_k"), -1.0); }, TEXT("HeatLossWPerK") },
		{ TEXT("heater set off its dial"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("heaters"))[0]->AsObject()->SetNumberField(TEXT("setpoint_c"), 40.0); }, TEXT("SetpointC must be within 18..32") },
		{ TEXT("heater of negative power"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("heaters"))[0]->AsObject()->SetNumberField(TEXT("power_w"), -5.0); }, TEXT("PowerW must be within 0..5000") },
		{ TEXT("missing heater field"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("heaters"))[0]->AsObject()->RemoveField(TEXT("energy_used_wh")); }, TEXT("tanks[0].heaters[0].energy_used_wh: is missing.") },
		{ TEXT("heaters while marked to come from the setup"), [](FJsonObject& Root) { FirstTank(Root).SetBoolField(TEXT("heaters_from_setup"), true); }, TEXT("marked to take its heaters from its setup") },
		{ TEXT("light timer off the clock"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("lights"))[0]->AsObject()->SetNumberField(TEXT("on_hour"), 25.0); }, TEXT("OnHour must be within 0..24") },
		{ TEXT("light too bright"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("lights"))[0]->AsObject()->SetNumberField(TEXT("intensity"), 9.0); }, TEXT("Intensity") },
		{ TEXT("missing light field"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("lights"))[0]->AsObject()->RemoveField(TEXT("powered")); }, TEXT("tanks[0].lights[0].powered: is missing.") },
		{ TEXT("lights while marked to come from the setup"), [](FJsonObject& Root) { FirstTank(Root).SetBoolField(TEXT("lights_from_setup"), true); }, TEXT("marked to take its lights from its setup") },
		{ TEXT("unknown air pump mode"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("air_pumps"))[0]->AsObject()->SetStringField(TEXT("mode"), TEXT("sometimes")); }, TEXT("\"sometimes\" is not an air pump mode") },
		{ TEXT("air pump of negative airflow"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("air_pumps"))[0]->AsObject()->SetNumberField(TEXT("airflow_lph"), -1.0); }, TEXT("AirflowLph") },
		{ TEXT("missing air pumps"), [](FJsonObject& Root) { FirstTank(Root).RemoveField(TEXT("air_pumps")); }, TEXT("tanks[0].air_pumps: is missing.") },
		{ TEXT("air pumps while marked to come from the setup"), [](FJsonObject& Root) { FirstTank(Root).SetBoolField(TEXT("air_pumps_from_setup"), true); }, TEXT("marked to take its air pumps from its setup") },
		{ TEXT("feeder holding more than its hopper"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("feeders"))[0]->AsObject()->SetNumberField(TEXT("food_in_hopper_mg"), 9000.0); }, TEXT("FoodInHopperMg must be within") },
		{ TEXT("feeding hours falling"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("feeders"))[0]->AsObject()->SetArrayField(TEXT("feeding_hours"), { MakeShared<FJsonValueNumber>(19.0), MakeShared<FJsonValueNumber>(8.0) });
			}, TEXT("feeding hours must rise") },
		{ TEXT("feeding hours not numbers"), [](FJsonObject& Root)
			{
				FirstTank(Root).GetArrayField(TEXT("feeders"))[0]->AsObject()->SetArrayField(TEXT("feeding_hours"), { MakeShared<FJsonValueString>(TEXT("noon")) });
			}, TEXT("tanks[0].feeders[0].feeding_hours: must be a list of numbers.") },
		{ TEXT("feedings a day not whole"), [](FJsonObject& Root) { FirstTank(Root).GetArrayField(TEXT("feeders"))[0]->AsObject()->SetNumberField(TEXT("max_feedings_per_day"), 2.5); }, TEXT("max_feedings_per_day: must be a whole number.") },
		{ TEXT("missing feeders"), [](FJsonObject& Root) { FirstTank(Root).RemoveField(TEXT("feeders")); }, TEXT("tanks[0].feeders: is missing.") },
		{ TEXT("feeders while marked to come from the setup"), [](FJsonObject& Root) { FirstTank(Root).SetBoolField(TEXT("feeders_from_setup"), true); }, TEXT("marked to take its feeders from its setup") },
		{ TEXT("feeder id shared with another tank's light"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString LightId = Tanks[0]->AsObject()->GetArrayField(TEXT("lights"))[0]->AsObject()->GetStringField(TEXT("light_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("feeders"))[0]->AsObject()->SetStringField(TEXT("feeder_id"), LightId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
		{ TEXT("light id shared by two tanks"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString LightId = Tanks[0]->AsObject()->GetArrayField(TEXT("lights"))[0]->AsObject()->GetStringField(TEXT("light_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("lights"))[0]->AsObject()->SetStringField(TEXT("light_id"), LightId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
		{ TEXT("air pump id shared with another tank's heater"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString HeaterId = Tanks[0]->AsObject()->GetArrayField(TEXT("heaters"))[0]->AsObject()->GetStringField(TEXT("heater_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("air_pumps"))[0]->AsObject()->SetStringField(TEXT("air_pump_id"), HeaterId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
		{ TEXT("heater id shared by two tanks"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString HeaterId = Tanks[0]->AsObject()->GetArrayField(TEXT("heaters"))[0]->AsObject()->GetStringField(TEXT("heater_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("heaters"))[0]->AsObject()->SetStringField(TEXT("heater_id"), HeaterId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
		{ TEXT("dead fish id shared by two tanks"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString FishId = Tanks[0]->AsObject()->GetArrayField(TEXT("dead_fish"))[0]->AsObject()->GetStringField(TEXT("fish_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("dead_fish"))[0]->AsObject()->SetStringField(TEXT("fish_id"), FishId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
		{ TEXT("id shared by two tanks"), [](FJsonObject& Root)
			{
				const TArray<TSharedPtr<FJsonValue>>& Tanks = Root.GetArrayField(TEXT("tanks"));
				const FString FishId = Tanks[0]->AsObject()->GetArrayField(TEXT("fish"))[0]->AsObject()->GetStringField(TEXT("fish_id"));
				Tanks[1]->AsObject()->GetArrayField(TEXT("fish"))[0]->AsObject()->SetStringField(TEXT("fish_id"), FishId);
			}, TEXT("is used by tanks[0] and by tanks[1]") },
	};
	for (const FCase& Case : Cases)
	{
		Errors.Reset();
		const bool bRead = DecodeEdited(Data, Case.Edit, Errors);
		TestTrue(FString::Printf(TEXT("Refused: %s (got: %s)"), Case.Name, *FString::Join(Errors, TEXT(" | "))), !bRead && AnyContains(Errors, Case.Expected));
	}

	// A value the JSON reader accepts but no simulation produces.
	{
		FString Text = AquariaSaveCodec::ToJsonString(Data);
		const int32 Start = Text.Find(TEXT("\"ph\": "));
		const int32 End = Start == INDEX_NONE ? INDEX_NONE : Text.Find(TEXT(","), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start);
		if (TestTrue(TEXT("The pH is in the file"), End != INDEX_NONE))
		{
			Text = Text.Left(Start) + TEXT("\"ph\": NaN") + Text.Mid(End);
			Errors.Reset();
			TestFalse(TEXT("A NaN in the file is refused"), Decode(Text, Out, Errors));
			TestTrue(TEXT("...naming the value"), AnyContains(Errors, TEXT("Ph must be within 0..14")));
		}
	}

	// Unknown fields are ignored: a hand-added note does not break a save.
	Errors.Reset();
	TestTrue(TEXT("Unknown fields are ignored"), DecodeEdited(Data, [](FJsonObject& Root) { Root.SetStringField(TEXT("note"), TEXT("my best tank")); }, Errors));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveMigrationTest, "Aquaria.Save.Migration", AquariaTest::Flags)

bool FAquariaSaveMigrationTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSaveTests;
	TArray<FString> Errors;
	TestTrue(TEXT("The game's migrations are complete for its current version"), FAquariaSaveMigrator::MakeDefault().Validate(Errors));
	TestEqual(TEXT("The game reads its current layout"), FAquariaSaveMigrator::MakeDefault().GetCurrentVersion(), AquariaSave::CurrentSchemaVersion);

	// A made-up history: version 1 had "old_name", version 2 renamed it, version 3 added "added".
	TArray<FString> Order;
	TArray<FAquariaSaveMigrationStep> Steps;
	Steps.Add({ 1, TEXT("renames old_name to new_name"), [&Order](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		Order.Add(TEXT("1"));
		FString Value;
		if (!Root.TryGetStringField(TEXT("old_name"), Value))
		{
			OutErrors.Add(TEXT("old_name is missing"));
			return false;
		}
		Root.RemoveField(TEXT("old_name"));
		Root.SetStringField(TEXT("new_name"), Value);
		return true;
	} });
	Steps.Add({ 2, TEXT("adds added"), [&Order](FJsonObject& Root, TArray<FString>& OutErrors)
	{
		Order.Add(TEXT("2"));
		Root.SetNumberField(TEXT("added"), 42.0);
		return true;
	} });
	const FAquariaSaveMigrator Migrator(3, Steps);
	Errors.Reset();
	TestTrue(TEXT("A complete history validates"), Migrator.Validate(Errors));

	FJsonObject Old;
	Old.SetNumberField(TEXT("schema_version"), 1);
	Old.SetStringField(TEXT("old_name"), TEXT("value"));
	TArray<FString> Applied;
	Errors.Reset();
	TestTrue(TEXT("A version 1 save is brought up to version 3"), Migrator.Migrate(Old, Applied, Errors));
	TestEqual(TEXT("...one step at a time, in order"), FString::Join(Order, TEXT(",")), FString(TEXT("1,2")));
	int32 Version = 0;
	TestTrue(TEXT("...ending at version 3"), AquariaSaveCodec::ReadSchemaVersion(Old, Version) && Version == 3);
	TestTrue(TEXT("...with every change made"), Old.GetStringField(TEXT("new_name")) == TEXT("value") && !Old.HasField(TEXT("old_name")) && Old.GetNumberField(TEXT("added")) == 42.0);
	TestTrue(TEXT("...and reported"), Applied.Num() == 2 && Applied[0].Contains(TEXT("from version 1 to 2")));

	FJsonObject Middle;
	Middle.SetNumberField(TEXT("schema_version"), 2);
	Order.Reset();
	Applied.Reset();
	TestTrue(TEXT("A version 2 save runs only the later step"), Migrator.Migrate(Middle, Applied, Errors) && FString::Join(Order, TEXT(",")) == TEXT("2"));

	FJsonObject Current;
	Current.SetNumberField(TEXT("schema_version"), 3);
	Order.Reset();
	TestTrue(TEXT("A current save is left alone"), Migrator.Migrate(Current, Applied, Errors) && Order.IsEmpty());

	FJsonObject Newer;
	Newer.SetNumberField(TEXT("schema_version"), 4);
	Errors.Reset();
	TestFalse(TEXT("A save from a newer game is refused"), Migrator.Migrate(Newer, Applied, Errors));
	TestTrue(TEXT("...saying so"), AnyContains(Errors, TEXT("newer version of the game")));

	FJsonObject Broken;
	Broken.SetNumberField(TEXT("schema_version"), 1);
	Errors.Reset();
	TestFalse(TEXT("A failing step stops the upgrade"), Migrator.Migrate(Broken, Applied, Errors));
	TestTrue(TEXT("...with its reason"), AnyContains(Errors, TEXT("old_name is missing")) && AnyContains(Errors, TEXT("migration from save version 1 failed")));

	FJsonObject NoVersion;
	Errors.Reset();
	TestFalse(TEXT("A save without a version is refused"), Migrator.Migrate(NoVersion, Applied, Errors));

	const FAquariaSaveMigrator Gap(3, { Steps[1] });
	Errors.Reset();
	TestFalse(TEXT("A history with a missing step does not validate"), Gap.Validate(Errors));

	// The game's own history: a version 1 save (no aquascape) loads, each tank marked to take its
	// aquascape from its setup.
	{
		const TSharedRef<FJsonObject> V1 = AquariaSaveCodec::ToJson(MakeSave());
		V1->SetNumberField(TEXT("schema_version"), 1);
		for (const TSharedPtr<FJsonValue>& Tank : V1->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
			Tank->AsObject()->RemoveField(TEXT("scape"));
			Tank->AsObject()->RemoveField(TEXT("scape_from_setup"));
			RemoveCarbonateFields(*Tank->AsObject());
			RemoveHealthFields(*Tank->AsObject());
			RemoveAlgaeFields(*Tank->AsObject());
			Tank->AsObject()->RemoveField(TEXT("plants"));
			Tank->AsObject()->RemoveField(TEXT("plant_litter_mg"));
			Tank->AsObject()->RemoveField(TEXT("plant_litter_n_mg_n"));
			for (const TCHAR* Field : { TEXT("added_with_plants_mg_n"), TEXT("removed_with_plants_mg_n"), TEXT("removed_by_trimming_mg_n") })
			{
				Tank->AsObject()->GetObjectField(TEXT("ledger"))->RemoveField(Field);
			}
		}
		FString V1Text;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&V1Text);
		FJsonSerializer::Serialize(V1, Writer);
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 1 save loads"), AquariaSaveCodec::FromJsonString(V1Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded, and the upgrades are reported"), Loaded.SchemaVersion == AquariaSave::CurrentSchemaVersion && AnyContains(Notes, TEXT("from version 1 to 2")) && AnyContains(Notes, TEXT("from version 2 to 3")) && AnyContains(Notes, TEXT("from version 3 to 4")) && AnyContains(Notes, TEXT("from version 4 to 5"))
				&& AnyContains(Notes, TEXT("from version 5 to 6")) && AnyContains(Notes, TEXT("from version 6 to 7")) && AnyContains(Notes, TEXT("from version 7 to 8")) && AnyContains(Notes, TEXT("from version 8 to 9"))
				&& AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")));
			TestTrue(TEXT("...each tank taking its aquascape from its setup"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].bScapeFromSetup && Loaded.Tanks[0].ScapeItems.IsEmpty() && Loaded.Tanks[1].bScapeFromSetup);
			TestTrue(TEXT("...with no plants yet"), Loaded.Tanks[0].Plants.IsEmpty() && Loaded.Tanks[0].Ledger.AddedWithPlantsMgN == 0.0);
			TestEqual(TEXT("...with everything else as saved"), Loaded.Tanks[0].Water.NitrateMgN, MakeSave().Tanks[0].Water.NitrateMgN);
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
		FJsonObject NoTanks;
		NoTanks.SetNumberField(TEXT("schema_version"), 1);
		TArray<FString> Upgrades;
		Errors.Reset();
		TestFalse(TEXT("A version 1 save without a tank list cannot be upgraded"), FAquariaSaveMigrator::MakeDefault().Migrate(NoTanks, Upgrades, Errors));
	}

	// A version 2 save (aquascape, no plant growth) loads with no plants and keeps its aquascape;
	// the tank plants its plant items again when it takes the state (Aquaria.World tests).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V2 = AquariaSaveCodec::ToJson(Saved);
		V2->SetNumberField(TEXT("schema_version"), 2);
		for (const TSharedPtr<FJsonValue>& Tank : V2->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
			RemoveCarbonateFields(*Tank->AsObject());
			RemoveHealthFields(*Tank->AsObject());
			RemoveAlgaeFields(*Tank->AsObject());
			Tank->AsObject()->RemoveField(TEXT("plants"));
			Tank->AsObject()->RemoveField(TEXT("plant_litter_mg"));
			Tank->AsObject()->RemoveField(TEXT("plant_litter_n_mg_n"));
			for (const TCHAR* Field : { TEXT("added_with_plants_mg_n"), TEXT("removed_with_plants_mg_n"), TEXT("removed_by_trimming_mg_n") })
			{
				Tank->AsObject()->GetObjectField(TEXT("ledger"))->RemoveField(Field);
			}
		}
		FString V2Text;
		FJsonSerializer::Serialize(V2, TJsonWriterFactory<>::Create(&V2Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 2 save loads"), AquariaSaveCodec::FromJsonString(V2Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded fourteen times, and the upgrades are reported"), Notes.Num() == 14 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 2 to 3")) && AnyContains(Notes, TEXT("from version 3 to 4"))
				&& AnyContains(Notes, TEXT("from version 4 to 5")) && AnyContains(Notes, TEXT("from version 5 to 6")) && AnyContains(Notes, TEXT("from version 6 to 7"))
				&& AnyContains(Notes, TEXT("from version 7 to 8")));
			TestTrue(TEXT("...keeping its aquascape"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].ScapeItems == Saved.Tanks[0].ScapeItems && !Loaded.Tanks[0].bScapeFromSetup);
			TestTrue(TEXT("...with no plants and no plant nitrogen in its ledger yet"), Loaded.Tanks[0].Plants.IsEmpty()
				&& Loaded.Tanks[0].Ledger.AddedWithPlantsMgN == 0.0 && Loaded.Tanks[0].Ledger.RemovedWithPlantsMgN == 0.0 && Loaded.Tanks[0].Ledger.RemovedByTrimmingMgN == 0.0
				&& Loaded.Tanks[0].PlantLitterMg == 0.0 && Loaded.Tanks[0].PlantLitterNMgN == 0.0);
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 3 save (plants, no algae) loads with clean glass and no floating algae, everything else as saved.
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V3 = AquariaSaveCodec::ToJson(Saved);
		V3->SetNumberField(TEXT("schema_version"), 3);
		for (const TSharedPtr<FJsonValue>& Tank : V3->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
			RemoveCarbonateFields(*Tank->AsObject());
			RemoveHealthFields(*Tank->AsObject());
			RemoveAlgaeFields(*Tank->AsObject());
		}
		FString V3Text;
		FJsonSerializer::Serialize(V3, TJsonWriterFactory<>::Create(&V3Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 3 save loads"), AquariaSaveCodec::FromJsonString(V3Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded thirteen times, and the upgrades are reported"), Notes.Num() == 13 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 3 to 4")) && AnyContains(Notes, TEXT("from version 4 to 5"))
				&& AnyContains(Notes, TEXT("from version 5 to 6")) && AnyContains(Notes, TEXT("from version 6 to 7")) && AnyContains(Notes, TEXT("from version 7 to 8")));
			TestTrue(TEXT("...with clean glass and no floating algae"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].AlgaeFilmMg == 0.0 && Loaded.Tanks[0].AlgaeFilmNMgN == 0.0
				&& Loaded.Tanks[0].Water.SuspendedAlgaeMg == 0.0 && Loaded.Tanks[0].Water.SuspendedAlgaeNMgN == 0.0);
			TestTrue(TEXT("...keeping its plants and water"), Loaded.Tanks[0].Plants.Num() == Saved.Tanks[0].Plants.Num()
				&& Loaded.Tanks[0].Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN && Loaded.Tanks[0].PlantLitterMg == Saved.Tanks[0].PlantLitterMg);
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 4 save (algae, no fish health) loads with every fish healthy and calm, no dead
	// fish and an empty species table (the tank fills it from the content when it takes the state).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V4 = AquariaSaveCodec::ToJson(Saved);
		V4->SetNumberField(TEXT("schema_version"), 4);
		for (const TSharedPtr<FJsonValue>& Tank : V4->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
			RemoveCarbonateFields(*Tank->AsObject());
			RemoveHealthFields(*Tank->AsObject());
		}
		FString V4Text;
		FJsonSerializer::Serialize(V4, TJsonWriterFactory<>::Create(&V4Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 4 save loads"), AquariaSaveCodec::FromJsonString(V4Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded twelve times, and the upgrades are reported"), Notes.Num() == 12 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 4 to 5")) && AnyContains(Notes, TEXT("from version 5 to 6"))
				&& AnyContains(Notes, TEXT("from version 6 to 7")) && AnyContains(Notes, TEXT("from version 7 to 8")));
			const bool bAllWell = Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].Fish.Num() == Saved.Tanks[0].Fish.Num()
				&& !Loaded.Tanks[0].Fish.ContainsByPredicate([](const FAquariaFishState& Fish) { return Fish.Health != 1.0 || Fish.Stress != 0.0; });
			TestTrue(TEXT("...every fish healthy and calm"), bAllWell);
			TestTrue(TEXT("...no dead fish, no species values and no dead-fish nitrogen yet"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].DeadFish.IsEmpty() && Loaded.Tanks[0].Species.IsEmpty()
				&& Loaded.Tanks[0].Ledger.AddedByDeadFishMgN == 0.0 && Loaded.Tanks[0].Ledger.RemovedWithDeadFishMgN == 0.0);
			TestTrue(TEXT("...keeping its algae and water"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].AlgaeFilmMg == Saved.Tanks[0].AlgaeFilmMg
				&& Loaded.Tanks[0].Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN);
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 5 save (fish health, pH a fixed number) loads with a soft-water KH and the
	// dissolved CO2 that holds its saved pH, so the water is the same as when it was saved.
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V5 = AquariaSaveCodec::ToJson(Saved);
		V5->SetNumberField(TEXT("schema_version"), 5);
		for (const TSharedPtr<FJsonValue>& Tank : V5->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
			RemoveCarbonateFields(*Tank->AsObject());
		}
		FString V5Text;
		FJsonSerializer::Serialize(V5, TJsonWriterFactory<>::Create(&V5Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 5 save loads"), AquariaSaveCodec::FromJsonString(V5Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded eleven times, and the upgrades are reported"), Notes.Num() == 11 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 5 to 6")) && AnyContains(Notes, TEXT("from version 6 to 7"))
				&& AnyContains(Notes, TEXT("from version 7 to 8")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				const FAquariaWaterState& Water = Loaded.Tanks[0].Water;
				TestEqual(TEXT("...with the migration's KH"), Water.GetKhDkh(), AquariaSave::MigratedKhDkh, 1e-9);
				TestEqual(TEXT("...keeping its saved pH"), Water.Ph, Saved.Tanks[0].Water.Ph);
				TestEqual(TEXT("...and the dissolved CO2 holds that pH"), AquariaCarbonate::GetEquilibriumPh(Water), Saved.Tanks[0].Water.Ph, 1e-6);
				TestTrue(TEXT("...which is some carbon"), Water.InorganicCarbonMgCO2 > 0.0);
				FAquariaTankState Tank = Loaded.Tanks[0];
				FAquariaTankSimulator::Step(Tank, FAquariaSimTuning(), 60.0);
				TestTrue(TEXT("...and one minute later the pH has hardly moved"), FMath::Abs(Tank.Water.Ph - Saved.Tanks[0].Water.Ph) < 0.05);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 6 save (carbonate chemistry, no organics or chemical media) loads with clear water,
	// no tannins left in its items, every medium catching particles as version 6 tanks did, and its
	// chemical media inert until the player replaces them.
	{
		const FAquariaSaveData Saved = MakeSave();
		TestTrue(TEXT("The lived-in tank has dissolved organics, tannins left and a part-used carbon (so the migration has something to clear)"),
			Saved.Tanks[0].Water.DissolvedOrganicsMg > 0.0 && Saved.Tanks[0].ScapeItems[2].TanninRemainingMg > 0.0
			&& Saved.Tanks[0].Filters[0].MediaSlots[2].ChemicalLoad > 0.0);
		const TSharedRef<FJsonObject> V6 = AquariaSaveCodec::ToJson(Saved);
		V6->SetNumberField(TEXT("schema_version"), 6);
		for (const TSharedPtr<FJsonValue>& Tank : V6->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
			RemoveOrganicsFields(*Tank->AsObject());
		}
		FString V6Text;
		FJsonSerializer::Serialize(V6, TJsonWriterFactory<>::Create(&V6Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 6 save loads"), AquariaSaveCodec::FromJsonString(V6Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded ten times, and the upgrades are reported"), Notes.Num() == 10 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 6 to 7")) && AnyContains(Notes, TEXT("from version 7 to 8")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				const FAquariaTankState& Tank = Loaded.Tanks[0];
				TestEqual(TEXT("...with no dissolved organics"), Tank.Water.DissolvedOrganicsMg, 0.0);
				TestFalse(TEXT("...no tannins left in any item"), Tank.ScapeItems.ContainsByPredicate([](const FAquariaScapeItemState& Item) { return Item.TanninRemainingMg != 0.0 || Item.TanninReleasePerDay != 0.0; }));
				const TArray<FAquariaMediaSlotState>& Media = Tank.Filters[0].MediaSlots;
				TestFalse(TEXT("...every medium catching particles at the migration's efficiency"), Media.ContainsByPredicate([](const FAquariaMediaSlotState& Slot) { return Slot.CaptureEfficiency != AquariaSave::MigratedCaptureEfficiency; }));
				TestTrue(TEXT("...and the chemical medium inert: no target, nothing held"), Media[2].Process == EAquariaFilterProcess::Chemical && !Media[2].IsActiveChemical()
					&& Media[2].ChemicalTarget == EAquariaChemicalTarget::None && Media[2].ChemicalLoad == 0.0 && Media[2].ChemicalEfficiency == 0.0);
				TestTrue(TEXT("...keeping its water, aquascape and media otherwise"), Tank.Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN && Tank.Water.Ph == Saved.Tanks[0].Water.Ph
					&& Tank.ScapeItems == Saved.Tanks[0].ScapeItems && Media[0].DebrisDegradableMg == Saved.Tanks[0].Filters[0].MediaSlots[0].DebrisDegradableMg);
				FAquariaTankState Stepped = Tank;
				FAquariaTankSimulator::Step(Stepped, FAquariaSimTuning(), 60.0);
				TArray<FString> StepErrors;
				TestTrue(TEXT("...and it runs: one step later the state is valid"), AquariaStateValidation::ValidateTank(Stepped, StepErrors));
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 7 save (no heat) loads with a room as warm as its water, no heat loss (so the
	// temperature stays where it was) and no heaters, marked to take its heaters from its setup;
	// the tank gives it the setup's room and heater when it takes the state (Aquaria.World tests).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V7 = AquariaSaveCodec::ToJson(Saved);
		V7->SetNumberField(TEXT("schema_version"), 7);
		for (const TSharedPtr<FJsonValue>& Tank : V7->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
			RemoveHeatFields(*Tank->AsObject());
		}
		FString V7Text;
		FJsonSerializer::Serialize(V7, TJsonWriterFactory<>::Create(&V7Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 7 save loads"), AquariaSaveCodec::FromJsonString(V7Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded nine times, and the upgrades are reported"), Notes.Num() == 9 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 7 to 8")) && AnyContains(Notes, TEXT("from version 8 to 9")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				const FAquariaTankState& Tank = Loaded.Tanks[0];
				TestTrue(TEXT("...the room as warm as the saved water, without a daily swing"), Tank.Room.MeanTemperatureC == Saved.Tanks[0].Water.TemperatureC
					&& Tank.Room.DailySwingC == 0.0 && Tank.Room.WarmestHour == AquariaSave::MigratedWarmestHour);
				TestTrue(TEXT("...no heat loss and no heaters, marked to take them from its setup"), Tank.HeatLossWPerK == 0.0 && Tank.Heaters.IsEmpty() && Tank.bHeatersFromSetup);
				TestTrue(TEXT("...keeping its water and aquascape"), Tank.Water.TemperatureC == Saved.Tanks[0].Water.TemperatureC && Tank.Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN
					&& Tank.ScapeItems == Saved.Tanks[0].ScapeItems);
				FAquariaTankState Stepped = Tank;
				for (int32 Step = 0; Step < 60; ++Step)
				{
					FAquariaTankSimulator::Step(Stepped, FAquariaSimTuning(), 60.0);
				}
				TArray<FString> StepErrors;
				TestTrue(TEXT("...and it runs: an hour later the state is valid"), AquariaStateValidation::ValidateTank(Stepped, StepErrors));
				TestEqual(TEXT("...and its temperature has not moved"), Stepped.Water.TemperatureC, Tank.Water.TemperatureC);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 8 save (one light schedule for every tank, no air pumps) loads with no lights and
	// no air pumps, each tank marked to take them from its setup; the tank gives it the setup's
	// light (the old schedule's) and air pump when it takes the state (Aquaria.World tests).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V8 = AquariaSaveCodec::ToJson(Saved);
		V8->SetNumberField(TEXT("schema_version"), 8);
		for (const TSharedPtr<FJsonValue>& Tank : V8->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
			RemoveLightFields(*Tank->AsObject());
		}
		FString V8Text;
		FJsonSerializer::Serialize(V8, TJsonWriterFactory<>::Create(&V8Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 8 save loads"), AquariaSaveCodec::FromJsonString(V8Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded eight times, and the upgrades are reported"), Notes.Num() == 8 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 8 to 9")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				const FAquariaTankState& Tank = Loaded.Tanks[0];
				TestTrue(TEXT("...no lights and no air pumps, marked to take them from its setup"),
					Tank.Lights.IsEmpty() && Tank.bLightsFromSetup && Tank.AirPumps.IsEmpty() && Tank.bAirPumpsFromSetup);
				TestTrue(TEXT("...keeping its water, heaters and aquascape"), Tank.Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN
					&& Tank.Heaters.Num() == 1 && Tank.ScapeItems == Saved.Tanks[0].ScapeItems);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 9 save (every filter drove its own water with a pump) loads with each filter
	// stirring the surface as a canister does and driven by no air.
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V9 = AquariaSaveCodec::ToJson(Saved);
		V9->SetNumberField(TEXT("schema_version"), 9);
		for (const TSharedPtr<FJsonValue>& Tank : V9->GetArrayField(TEXT("tanks")))
		{
			RemoveFilterTypeFields(*Tank->AsObject());
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
		}
		FString V9Text;
		FJsonSerializer::Serialize(V9, TJsonWriterFactory<>::Create(&V9Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 9 save loads"), AquariaSaveCodec::FromJsonString(V9Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded seven times, and the upgrades are reported"), Notes.Num() == 7 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 9 to 10")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				for (const FAquariaTankState& Tank : Loaded.Tanks)
				{
					const FAquariaFilterState& Filter = Tank.Filters[0];
					TestTrue(TEXT("...each filter stirring the surface as a canister does, driven by its own pump"),
						Filter.SurfaceAgitation == 1.0 && Filter.AirLiftWaterPerAir == 0.0 && Filter.DrivingAirLph == 0.0 && !Filter.IsAirDriven());
				}
				TestTrue(TEXT("...keeping its media, lights and water"), Loaded.Tanks[0].Filters[0].MediaSlots.Num() == Saved.Tanks[0].Filters[0].MediaSlots.Num()
					&& Loaded.Tanks[0].Lights.Num() == Saved.Tanks[0].Lights.Num() && Loaded.Tanks[0].Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 10 save (no automatic feeders) loads with no feeders, each tank marked to take its
	// setup's; the tank installs them when it takes the state (Aquaria.World tests).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V10 = AquariaSaveCodec::ToJson(Saved);
		V10->SetNumberField(TEXT("schema_version"), 10);
		for (const TSharedPtr<FJsonValue>& Tank : V10->GetArrayField(TEXT("tanks")))
		{
			RemoveWearFields(*Tank->AsObject());
			RemoveFeederFields(*Tank->AsObject());
		}
		FString V10Text;
		FJsonSerializer::Serialize(V10, TJsonWriterFactory<>::Create(&V10Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 10 save loads"), AquariaSaveCodec::FromJsonString(V10Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded six times, and the upgrades are reported"), Notes.Num() == 6 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 10 to 11")) && AnyContains(Notes, TEXT("from version 11 to 12")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				for (const FAquariaTankState& Tank : Loaded.Tanks)
				{
					TestTrue(TEXT("...no feeders, each tank marked to take its setup's"), Tank.Feeders.IsEmpty() && Tank.bFeedersFromSetup);
				}
				TestTrue(TEXT("...keeping its filters, air pumps and water"), Loaded.Tanks[1].Filters[0].DrivingAirLph == Saved.Tanks[1].Filters[0].DrivingAirLph
					&& Loaded.Tanks[0].AirPumps.Num() == 1 && Loaded.Tanks[0].Water.NitrateMgN == Saved.Tanks[0].Water.NitrateMgN);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 11 save (no equipment wear) loads with every part as new, each tank marked to take
	// its parts' lives from their models when it takes the state (Aquaria.World tests).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V11 = AquariaSaveCodec::ToJson(Saved);
		V11->SetNumberField(TEXT("schema_version"), 11);
		for (const TSharedPtr<FJsonValue>& Tank : V11->GetArrayField(TEXT("tanks")))
		{
			RemoveWearFields(*Tank->AsObject());
		}
		FString V11Text;
		FJsonSerializer::Serialize(V11, TJsonWriterFactory<>::Create(&V11Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(TEXT("A version 11 save loads"), AquariaSaveCodec::FromJsonString(V11Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded five times, and the upgrades are reported"), Notes.Num() == 5 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")) && AnyContains(Notes, TEXT("from version 11 to 12")) && AnyContains(Notes, TEXT("from version 12 to 13")));
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				for (const FAquariaTankState& Tank : Loaded.Tanks)
				{
					bool bAsNew = Tank.bLivesFromModels;
					for (const FAquariaFilterState& Filter : Tank.Filters)
					{
						bAsNew &= Filter.PumpLifeHours == 0.0;
					}
					for (const FAquariaHeaterState& Heater : Tank.Heaters)
					{
						bAsNew &= Heater.LifeHours == 0.0 && Heater.Condition == 1.0;
					}
					for (const FAquariaAirPumpState& Pump : Tank.AirPumps)
					{
						bAsNew &= Pump.LifeHours == 0.0 && Pump.Condition == 1.0;
					}
					for (const FAquariaFeederState& Feeder : Tank.Feeders)
					{
						bAsNew &= Feeder.LifeFeedings == 0 && Feeder.Condition == 1.0;
					}
					TestTrue(TEXT("...every part as new and waiting for its model's life, each tank marked to take them"), bAsNew
						&& Tank.Heaters.Num() == 1 && Tank.AirPumps.Num() == 1 && Tank.Feeders.Num() == 1);
				}
				TestTrue(TEXT("...keeping the filter pump's wear (version 11 saved it) and the feeder"), Loaded.Tanks[0].Filters[0].PumpCondition == Saved.Tanks[0].Filters[0].PumpCondition
					&& Loaded.Tanks[0].Feeders[0].FeedingsGiven == Saved.Tanks[0].Feeders[0].FeedingsGiven);
			}
		}
		else
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
		}
	}

	// A version 12 save (no economy) loads with a new game's coins and reputation, and each tank's
	// care tallied from its current day (M17).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V12 = AquariaSaveCodec::ToJson(Saved);
		V12->SetNumberField(TEXT("schema_version"), 12);
		V12->RemoveField(TEXT("economy"));
		for (const TSharedPtr<FJsonValue>& Tank : V12->GetArrayField(TEXT("tanks")))
		{
			Tank->AsObject()->RemoveField(TEXT("care"));
		}
		FString V12Text;
		FJsonSerializer::Serialize(V12, TJsonWriterFactory<>::Create(&V12Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(FString::Printf(TEXT("A version 12 save loads (%s)"), *FString::Join(Errors, TEXT(" | "))),
			AquariaSaveCodec::FromJsonString(V12Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded four times, and the upgrades are reported"), Notes.Num() == 4 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 12 to 13")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")));
			TestTrue(TEXT("...with a new game's coins and reputation, and no records"), Loaded.Economy.Funds == AquariaEconomy::StartingFunds
				&& Loaded.Economy.Reputation == AquariaEconomy::StartingReputation && Loaded.Economy.History.IsEmpty() && Loaded.Economy.Transactions.IsEmpty());
			if (TestEqual(TEXT("...both tanks"), Loaded.Tanks.Num(), 2))
			{
				for (const FAquariaTankState& Tank : Loaded.Tanks)
				{
					TestTrue(TEXT("...each tallying its care from its current day, with nothing yet"), Tank.Care.Day == AquariaUnits::DayNumber(Tank.SimTimeSeconds)
						&& Tank.Care.SampledSeconds == 0.0 && Tank.Care.WaterScoreSeconds == 0.0 && Tank.Care.FishScoreSeconds == 0.0 && Tank.Care.Deaths == 0);
				}
				TestEqual(TEXT("...keeping its water"), Loaded.Tanks[0].Water.NitrateMgN, Saved.Tanks[0].Water.NitrateMgN);
			}
		}
	}

	// A version 13 save (no objectives) loads with none complete and every tank starting toward them (M19).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V13 = AquariaSaveCodec::ToJson(Saved);
		V13->SetNumberField(TEXT("schema_version"), 13);
		V13->RemoveField(TEXT("progression"));
		for (const TSharedPtr<FJsonValue>& Tank : V13->GetArrayField(TEXT("tanks")))
		{
			Tank->AsObject()->RemoveField(TEXT("objective_streaks"));
		}
		FString V13Text;
		FJsonSerializer::Serialize(V13, TJsonWriterFactory<>::Create(&V13Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(FString::Printf(TEXT("A version 13 save loads (%s)"), *FString::Join(Errors, TEXT(" | "))),
			AquariaSaveCodec::FromJsonString(V13Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded three times, and the upgrades are reported"), Notes.Num() == 3 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 13 to 14")) && AnyContains(Notes, TEXT("from version 14 to 15")));
			TestTrue(TEXT("...with no objective complete"), Loaded.Progression.Completed.IsEmpty());
			TestTrue(TEXT("...no tank tracking any yet"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].ObjectiveStreaks.IsEmpty() && Loaded.Tanks[1].ObjectiveStreaks.IsEmpty());
			TestTrue(TEXT("...keeping the economy"), Loaded.Economy.Funds == Saved.Economy.Funds && Loaded.Economy.Transactions.Num() == Saved.Economy.Transactions.Num());
			TestEqual(TEXT("...its highest reputation the reputation saved"), Loaded.Progression.PeakReputation, Saved.Economy.Reputation);
		}
	}

	// A version 14 save (no highest reputation) takes the reputation saved, or a new game's when that is lower (M20).
	for (const double Reputation : { 37.25, 5.0 })
	{
		FAquariaSaveData Saved = MakeSave();
		Saved.Economy.Reputation = Reputation;
		const TSharedRef<FJsonObject> V14 = AquariaSaveCodec::ToJson(Saved);
		V14->SetNumberField(TEXT("schema_version"), 14);
		V14->GetObjectField(TEXT("progression"))->RemoveField(TEXT("peak_reputation"));
		FString V14Text;
		FJsonSerializer::Serialize(V14, TJsonWriterFactory<>::Create(&V14Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(FString::Printf(TEXT("A version 14 save loads (%s)"), *FString::Join(Errors, TEXT(" | "))),
			AquariaSaveCodec::FromJsonString(V14Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded twice, and the upgrades are reported"), Notes.Num() == 2 && AnyContains(Notes, TEXT("from version 15 to 16")) && AnyContains(Notes, TEXT("from version 14 to 15")));
			TestEqual(FString::Printf(TEXT("...its highest reputation from a reputation of %g"), Reputation), Loaded.Progression.PeakReputation, FMath::Max(Reputation, AquariaEconomy::StartingReputation));
			TestTrue(TEXT("...keeping its objectives"), Loaded.Progression.Completed.Num() == Saved.Progression.Completed.Num());
		}
	}

	// A version 15 save (every hour scored, fish or not) counts its days as stocked throughout, as they were scored (M23).
	{
		const FAquariaSaveData Saved = MakeSave();
		const TSharedRef<FJsonObject> V15 = AquariaSaveCodec::ToJson(Saved);
		V15->SetNumberField(TEXT("schema_version"), 15);
		for (const TSharedPtr<FJsonValue>& Tank : V15->GetArrayField(TEXT("tanks")))
		{
			Tank->AsObject()->GetObjectField(TEXT("care"))->RemoveField(TEXT("stocked_seconds"));
		}
		for (const TSharedPtr<FJsonValue>& Day : V15->GetObjectField(TEXT("economy"))->GetArrayField(TEXT("history")))
		{
			Day->AsObject()->RemoveField(TEXT("stocked_seconds"));
		}
		V15->RemoveField(TEXT("bought_tanks"));
		FString V15Text;
		FJsonSerializer::Serialize(V15, TJsonWriterFactory<>::Create(&V15Text));
		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (TestTrue(FString::Printf(TEXT("A version 15 save loads (%s)"), *FString::Join(Errors, TEXT(" | "))),
			AquariaSaveCodec::FromJsonString(V15Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			TestTrue(TEXT("...upgraded once, and the upgrade is reported"), Notes.Num() == 1 && AnyContains(Notes, TEXT("from version 15 to 16")));
			TestTrue(TEXT("...each tank's day so far counted as stocked throughout"), Loaded.Tanks.Num() == 2 && Loaded.Tanks[0].Care.StockedSeconds == Saved.Tanks[0].Care.SampledSeconds
				&& Loaded.Tanks[1].Care.StockedSeconds == Saved.Tanks[1].Care.SampledSeconds && Loaded.Tanks[0].Care.WaterScoreSeconds == Saved.Tanks[0].Care.WaterScoreSeconds);
			TestTrue(TEXT("...and so is each day in the history"), Loaded.Economy.History.Num() == 1 && Loaded.Economy.History[0].StockedSeconds == Saved.Economy.History[0].SampledSeconds);
			TestTrue(TEXT("...with no tank bought (M23): version 15 had only the map's tanks"), Loaded.BoughtTanks.IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveStorageTest, "Aquaria.Save.Storage", AquariaTest::Flags)

bool FAquariaSaveStorageTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSaveTests;
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("SaveTests"), FGuid::NewGuid().ToString());
	const FAquariaSaveStorage Storage(Directory);
	IFileManager& Files = IFileManager::Get();
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };

	FString Reason;
	TestTrue(TEXT("A plain slot name is valid"), FAquariaSaveStorage::IsValidSlotName(TEXT("quick_1-a")));
	TestFalse(TEXT("An empty slot name is not"), FAquariaSaveStorage::IsValidSlotName(TEXT("")));
	TestFalse(TEXT("A slot name cannot leave the save folder"), FAquariaSaveStorage::IsValidSlotName(TEXT("../evil"), &Reason));
	TestTrue(TEXT("...and the reason says why"), Reason.Contains(TEXT("letters, digits")));
	for (const TCHAR* Device : { TEXT("CON"), TEXT("nul"), TEXT("Aux"), TEXT("PRN"), TEXT("COM1"), TEXT("lpt9") })
	{
		TestFalse(FString::Printf(TEXT("%s, a Windows device name, is not a slot name"), Device), FAquariaSaveStorage::IsValidSlotName(Device, &Reason) || !Reason.Contains(TEXT("reserves")));
	}
	TestTrue(TEXT("Names that only start like a device name are fine"), FAquariaSaveStorage::IsValidSlotName(TEXT("CONSOLE")) && FAquariaSaveStorage::IsValidSlotName(TEXT("COM10")) && FAquariaSaveStorage::IsValidSlotName(TEXT("COM0")));

	// The storage asks what a file is: here "good..." can be loaded, "newer..." comes from a newer
	// game, and anything else is damaged.
	auto Classify = [](const FString& Candidate)
	{
		return Candidate.StartsWith(TEXT("good")) ? EAquariaSaveFileState::Usable
			: Candidate.StartsWith(TEXT("newer")) ? EAquariaSaveFileState::FromNewerGame : EAquariaSaveFileState::Damaged;
	};
	auto Contents = [](const FString& Path)
	{
		FString Loaded;
		return FFileHelper::LoadFileToString(Loaded, *Path) ? Loaded : FString(TEXT("<no file>"));
	};
	const FString Slot = TEXT("slot");
	const FString Main = Storage.GetSlotPath(Slot);
	const FString Backup = Storage.GetBackupPath(Slot);
	auto Kept = [&Directory, &Slot](const TCHAR* Suffix) { return FPaths::Combine(Directory, Slot + Suffix); };
	TArray<FString> Errors;
	FString Text;

	TestFalse(TEXT("Nothing to read before the first save"), Storage.Read(Slot, false, Text, Errors));
	TestTrue(TEXT("The first save is written"), Storage.Write(Slot, TEXT("good 1"), Classify, Errors));
	TestTrue(TEXT("...as the latest save"), Storage.HasMain(Slot) && Storage.Read(Slot, false, Text, Errors) && Text == TEXT("good 1"));
	TestFalse(TEXT("...with no backup yet"), Storage.HasBackup(Slot));
	TestFalse(TEXT("No temporary file is left"), Files.FileExists(*(Main + TEXT(".tmp"))));

	TestTrue(TEXT("The second save is written"), Storage.Write(Slot, TEXT("good 2"), Classify, Errors));
	TestTrue(TEXT("...the first becomes the backup"), Storage.Read(Slot, true, Text, Errors) && Text == TEXT("good 1"));
	TestTrue(TEXT("...and the second is the latest"), Contents(Main) == TEXT("good 2"));
	TestFalse(TEXT("No set-aside backup is left"), Files.FileExists(*(Backup + TEXT(".old"))));

	// A damaged latest save must not push the last good save out of the backup.
	TestTrue(TEXT("Damage the latest save"), FFileHelper::SaveStringToFile(TEXT("garbage"), *Main));
	TestTrue(TEXT("Saving over a damaged save works"), Storage.Write(Slot, TEXT("good 3"), Classify, Errors));
	TestEqual(TEXT("...the backup still holds the last good save"), Contents(Backup), FString(TEXT("good 1")));
	TestEqual(TEXT("...the damaged file is kept apart"), Contents(Storage.GetDamagedPath(Slot)), FString(TEXT("garbage")));
	TestEqual(TEXT("...and the new save is the latest"), Contents(Main), FString(TEXT("good 3")));

	TestTrue(TEXT("Damage the latest save again"), FFileHelper::SaveStringToFile(TEXT("garbage 2"), *Main));
	TestTrue(TEXT("Saving over it works"), Storage.Write(Slot, TEXT("good 4"), Classify, Errors));
	TestTrue(TEXT("...and keeps both damaged files"), Contents(Storage.GetDamagedPath(Slot)) == TEXT("garbage") && Contents(Kept(TEXT(".damaged-2.json"))) == TEXT("garbage 2"));

	// A save from a newer game is kept apart, never taken for the backup or overwritten.
	TestTrue(TEXT("Put a save from a newer game in place"), FFileHelper::SaveStringToFile(TEXT("newer 1"), *Main));
	TestTrue(TEXT("Saving over it works"), Storage.Write(Slot, TEXT("good 5"), Classify, Errors));
	TestEqual(TEXT("...the newer save is kept apart"), Contents(Storage.GetNewerPath(Slot)), FString(TEXT("newer 1")));
	TestEqual(TEXT("...the backup still holds the last good save"), Contents(Backup), FString(TEXT("good 1")));

	// A backup this game cannot use is kept apart before a good save takes its place.
	TestTrue(TEXT("Put a newer game's save in the backup"), FFileHelper::SaveStringToFile(TEXT("newer 2"), *Backup));
	TestTrue(TEXT("Saving works"), Storage.Write(Slot, TEXT("good 6"), Classify, Errors));
	TestEqual(TEXT("...the newer backup is kept apart"), Contents(Kept(TEXT(".newer-2.json"))), FString(TEXT("newer 2")));
	TestTrue(TEXT("...the first newer save is still there"), Contents(Storage.GetNewerPath(Slot)) == TEXT("newer 1"));
	TestTrue(TEXT("...and the previous save is the backup"), Contents(Backup) == TEXT("good 5") && Contents(Main) == TEXT("good 6"));

	// When the previous save cannot be moved (here it is held open), nothing changes: the old
	// backup, set aside first, is put back.
	{
		const TUniquePtr<FArchive> Holder(Files.CreateFileReader(*Main));
		TestNotNull(TEXT("Hold the latest save open"), Holder.Get());
		Errors.Reset();
		TestFalse(TEXT("Saving fails while the latest save cannot be moved"), Storage.Write(Slot, TEXT("good 7"), Classify, Errors));
		TestTrue(TEXT("...saying nothing changed"), AnyContains(Errors, TEXT("the previous save and its backup are unchanged")));
	}
	TestTrue(TEXT("...the latest save and the backup are as they were"), Contents(Main) == TEXT("good 6") && Contents(Backup) == TEXT("good 5"));
	TestFalse(TEXT("...and nothing is left behind"), Files.FileExists(*(Backup + TEXT(".old"))) || Files.FileExists(*(Main + TEXT(".tmp"))));

	Errors.Reset();
	TestFalse(TEXT("An invalid slot name is refused when writing"), Storage.Write(TEXT("a/b"), TEXT("good"), Classify, Errors));
	TestTrue(TEXT("...saying why"), AnyContains(Errors, TEXT("letters, digits")));

	// A real save through the game's own classifier.
	const FString Save = AquariaSaveCodec::ToJsonString(MakeSave());
	const FAquariaSaveMigrator Migrator = FAquariaSaveMigrator::MakeDefault();
	TestTrue(TEXT("A real save is usable"), AquariaSaveCodec::Classify(Save, Migrator) == EAquariaSaveFileState::Usable);
	TestTrue(TEXT("A newer game's save is told apart"), AquariaSaveCodec::Classify(Save.Replace(*FString::Printf(TEXT("\"schema_version\": %d"), AquariaSave::CurrentSchemaVersion), TEXT("\"schema_version\": 77")), Migrator) == EAquariaSaveFileState::FromNewerGame);
	TestTrue(TEXT("A broken save is damaged"), AquariaSaveCodec::Classify(Save.Left(Save.Len() / 2), Migrator) == EAquariaSaveFileState::Damaged);
	TestTrue(TEXT("Another program's JSON is damaged, whatever its version"), AquariaSaveCodec::Classify(TEXT("{ \"schema_version\": 7 }"), Migrator) == EAquariaSaveFileState::Damaged);
	Errors.Reset();
	TestTrue(TEXT("A save is written"), Storage.Write(TEXT("real"), Save, [&Migrator](const FString& Candidate) { return AquariaSaveCodec::Classify(Candidate, Migrator); }, Errors));
	TestTrue(TEXT("...and reads back byte for byte"), Storage.Read(TEXT("real"), false, Text, Errors) && Text == Save);

	TestTrue(TEXT("Every file of a slot can be deleted, those kept apart included"), Storage.DeleteSlot(Slot) && !Storage.HasMain(Slot) && !Storage.HasBackup(Slot)
		&& !Files.FileExists(*Storage.GetDamagedPath(Slot)) && !Files.FileExists(*Kept(TEXT(".damaged-2.json")))
		&& !Files.FileExists(*Storage.GetNewerPath(Slot)) && !Files.FileExists(*Kept(TEXT(".newer-2.json"))));
	TestTrue(TEXT("...leaving other slots alone"), Storage.HasMain(TEXT("real")));
	return true;
}

// M30: golden saves. Each Fixtures/Saves/save_vNN.json was written by a build of its version (the
// last one, for every older version; Scripts/MakeGoldenFiles.ps1: that commit's
// AquariaSaveTests::MakeSave, codec and storage), so it is a real file of that version, not one
// made by taking fields away from today's. Today's code must read each one as the save subsystem
// reads a save (the storage, then the codec), upgrade it through every migration since, and keep
// all it held: only what a migration changes on purpose (Changed, each with its reason) may
// differ. What loading does after that (the room's check, applying it to the running tanks) needs
// the content the save names, and is tested with made-up saves in AquariaWorldTests.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAquariaSaveGoldenFilesTest, "Aquaria.Save.GoldenFiles", AquariaTest::Flags)

bool FAquariaSaveGoldenFilesTest::RunTest(const FString& Parameters)
{
	using namespace AquariaSaveTests;
	// The comparison itself: what it reports, and what it lets pass.
	{
		auto Parse = [this](const TCHAR* Json)
		{
			TSharedPtr<FJsonObject> Object;
			TestTrue(TEXT("The comparison's sample is JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object) && Object.IsValid());
			return MakeShared<FJsonValueObject>(Object.IsValid() ? Object : MakeShared<FJsonObject>());
		};
		const auto Old = Parse(TEXT("{\"same\":1,\"tank\":{\"name\":\"a\",\"fish\":[1,2]},\"on\":true,\"kind\":2,\"gone\":0,\"list\":[{\"x\":1,\"y\":2}],\"moved\":7}"));
		const auto New = Parse(TEXT("{\"same\":1,\"tank\":{\"name\":\"b\",\"fish\":[1]},\"on\":false,\"kind\":\"2\",\"list\":[{\"x\":9,\"y\":2}],\"added\":3}"));
		TArray<FString> Lost;
		AquariaTest::FindLostJson(Old, New, FString(), { TEXT("list[*].x"), TEXT("moved") }, Lost);
		const FString All = FString::Join(Lost, TEXT(" | "));
		TestTrue(FString::Printf(TEXT("The comparison reports a changed string, a shorter list, a changed flag, a changed type and a missing field, and nothing else (%s)"), *All),
			Lost.Num() == 5 && All.Contains(TEXT("tank.name: was \"a\", is \"b\"")) && All.Contains(TEXT("tank.fish: had 2 item(s), has 1")) && All.Contains(TEXT("on: was true, is false"))
			&& All.Contains(TEXT("kind: was JSON type")) && All.Contains(TEXT("gone: missing")));
		TArray<FString> Numbers;
		AquariaTest::FindLostJson(Parse(TEXT("{\"v\":0.1}")), Parse(TEXT("{\"v\":0.10000000000000002}")), FString(), {}, Numbers);
		TestTrue(TEXT("...a number that differs in its last digit"), Numbers.Num() == 1 && Numbers[0].StartsWith(TEXT("v: was")));
	}

	TArray<FString> Problems;
	const TMap<int32, FString> Files = AquariaTest::FindGoldenFiles(TEXT("Saves"), TEXT("save"), Problems);
	TestTrue(FString::Printf(TEXT("Every golden save's name gives its version, once (%s)"), *FString::Join(Problems, TEXT(" | "))), Problems.IsEmpty());
	// Every older version must have one: those are the saves players can have. The current
	// version's is written once a commit has it (Scripts/MakeGoldenFiles.ps1 -Commit HEAD), and
	// read here when it is there.
	for (int32 Version = 1; Version < AquariaSave::CurrentSchemaVersion; ++Version)
	{
		TestTrue(FString::Printf(TEXT("There is a golden save of version %d (Scripts/MakeGoldenFiles.ps1 writes it)"), Version), Files.Contains(Version));
	}
	TestFalse(TEXT("...and none of a version the game does not know"), Files.Contains(AquariaSave::CurrentSchemaVersion + 1));

	// What the migrations change on purpose; everything else must come through as it was.
	const TSet<FString> Changed = {
		TEXT("schema_version"), // the upgrade itself
	};
	for (const TPair<int32, FString>& File : Files)
	{
		const int32 Version = File.Key;
		const FString Slot = FPaths::GetBaseFilename(File.Value);
		// Read as the game reads a save: through the storage, then the codec.
		FString Text;
		TArray<FString> Errors;
		if (!TestTrue(FString::Printf(TEXT("Version %d: the file reads"), Version), FAquariaSaveStorage(FPaths::GetPath(File.Value)).Read(Slot, /*bBackup*/ false, Text, Errors)))
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
			continue;
		}
		TSharedPtr<FJsonObject> Old;
		if (!TestTrue(FString::Printf(TEXT("Version %d: the file is JSON"), Version), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Old) && Old.IsValid()))
		{
			continue;
		}
		int32 FileVersion = 0;
		TestTrue(FString::Printf(TEXT("Version %d: the file says it is of version %d"), Version, Version), AquariaSaveCodec::ReadSchemaVersion(*Old, FileVersion) && FileVersion == Version);

		FAquariaSaveData Loaded;
		TArray<FString> Notes;
		Errors.Reset();
		if (!TestTrue(FString::Printf(TEXT("Version %d: today's code reads and upgrades it, as the save subsystem reads a save"), Version), AquariaSaveCodec::FromJsonString(Text, FAquariaSaveMigrator::MakeDefault(), Loaded, Notes, Errors)))
		{
			AddInfo(FString::Join(Errors, TEXT(" | ")));
			continue;
		}
		TestEqual(FString::Printf(TEXT("Version %d: ...upgraded to version %d"), Version, AquariaSave::CurrentSchemaVersion), Loaded.SchemaVersion, AquariaSave::CurrentSchemaVersion);
		bool bEveryStep = true;
		for (int32 From = Version; From < AquariaSave::CurrentSchemaVersion; ++From)
		{
			bEveryStep &= AnyContains(Notes, *FString::Printf(TEXT("from version %d to %d"), From, From + 1));
		}
		TestTrue(FString::Printf(TEXT("Version %d: ...through every migration since, each reported (%d note(s))"), Version, Notes.Num()), bEveryStep && (Version < AquariaSave::CurrentSchemaVersion || Notes.IsEmpty()));

		TArray<FString> Lost;
		AquariaTest::FindLostJson(MakeShared<FJsonValueObject>(Old), MakeShared<FJsonValueObject>(AquariaSaveCodec::ToJson(Loaded)), FString(), Changed, Lost);
		if (!TestTrue(FString::Printf(TEXT("Version %d: ...keeping everything the file held (%d difference(s))"), Version, Lost.Num()), Lost.IsEmpty()))
		{
			for (int32 Index = 0; Index < FMath::Min(Lost.Num(), 12); ++Index)
			{
				AddInfo(FString::Printf(TEXT("Version %d: %s"), Version, *Lost[Index]));
			}
		}

		const FString Upgraded = AquariaSaveCodec::ToJsonString(Loaded);
		FAquariaSaveData Again;
		Errors.Reset();
		TestTrue(FString::Printf(TEXT("Version %d: the upgraded save saves and loads again unchanged"), Version), Decode(Upgraded, Again, Errors) && AquariaSaveCodec::ToJsonString(Again) == Upgraded);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
