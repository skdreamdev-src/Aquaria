#include "Room/AquariaRoomSubsystem.h"

#include "Aquaria.h"
#include "AquariaEconomy.h"
#include "AquariaTankSimulator.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Room/AquariaRoomLayout.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaFilterComponent.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaPriceView.h"
#include "UI/AquariaUnlockView.h"

#define LOCTEXT_NAMESPACE "AquariaRoomSubsystem"

bool UAquariaRoomSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return UAquariaSimulationSubsystem::SupportsWorldType(WorldType);
}

UAquariaSimulationSubsystem* UAquariaRoomSubsystem::GetSimulation() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UAquariaSimulationSubsystem>() : nullptr;
}

AAquariaTankActor* UAquariaRoomSubsystem::GetRoomTank() const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}
	// The placed tank with the lowest id, so the choice is the same every session.
	AAquariaTankActor* Room = nullptr;
	for (TActorIterator<AAquariaTankActor> It(World); It; ++It)
	{
		AAquariaTankActor* Tank = *It;
		if (!IsValid(Tank) || !Tank->IsRunningInSimulation() || FindBoughtTank(Tank->GetTankId()) || Spawned.Contains(Tank->GetTankId()))
		{
			continue;
		}
		if (!Room || Tank->GetTankId() < Room->GetTankId())
		{
			Room = Tank;
		}
	}
	return Room;
}

const UAquariaTankFormatCatalog* UAquariaRoomSubsystem::GetFormatCatalog() const
{
	const AAquariaTankActor* Room = GetRoomTank();
	return Room ? Room->Setup.TankFormatCatalog.Get() : nullptr;
}

AAquariaTankActor* UAquariaRoomSubsystem::FindSpawned(const FGuid& TankId) const
{
	const TWeakObjectPtr<AAquariaTankActor>* Tank = Spawned.Find(TankId);
	return Tank ? Tank->Get() : nullptr;
}

TArray<AAquariaTankActor*> UAquariaRoomSubsystem::GetTanks() const
{
	TArray<AAquariaTankActor*> Tanks;
	if (AAquariaTankActor* Room = GetRoomTank())
	{
		Tanks.Add(Room);
	}
	for (const FAquariaBoughtTank& Record : BoughtTanks)
	{
		if (AAquariaTankActor* Tank = FindSpawned(Record.TankId); IsValid(Tank))
		{
			Tanks.Add(Tank);
		}
	}
	return Tanks;
}

const FAquariaBoughtTank* UAquariaRoomSubsystem::FindBoughtTank(const FGuid& TankId) const
{
	return BoughtTanks.FindByPredicate([&TankId](const FAquariaBoughtTank& Record) { return Record.TankId == TankId; });
}

const UAquariaTankFormatDefinition* UAquariaRoomSubsystem::FindFormatOf(const AAquariaTankActor& Tank) const
{
	if (const FAquariaBoughtTank* Record = FindBoughtTank(Tank.GetTankId()))
	{
		const UAquariaTankFormatCatalog* Catalog = GetFormatCatalog();
		return Catalog ? Catalog->FindFormat(Record->FormatId) : nullptr;
	}
	return Tank.Setup.TankFormat.Get();
}

int32 UAquariaRoomSubsystem::FindFreeSlot() const
{
	for (int32 Slot = 1; Slot <= AquariaRoom::MaxBoughtTanks; ++Slot)
	{
		if (!BoughtTanks.ContainsByPredicate([Slot](const FAquariaBoughtTank& Record) { return Record.Slot == Slot; }))
		{
			return Slot;
		}
	}
	return INDEX_NONE;
}

EAquariaTankOffer UAquariaRoomSubsystem::GetOffer(const UAquariaTankFormatDefinition& Format, FText& OutReason) const
{
	OutReason = FText::GetEmpty();
	const UAquariaSimulationSubsystem* Simulation = GetSimulation();
	if (!Simulation || !GetRoomTank())
	{
		OutReason = LOCTEXT("NoRoom", "The room's own aquarium is not running, so no tank can be set up beside it.");
		return EAquariaTankOffer::NoRoom;
	}
	// A format whose data is broken is not sold; the room's own tank still runs (its setup warns).
	TArray<FString> Errors;
	if (!Format.Validate(Errors))
	{
		OutReason = FText::Format(LOCTEXT("Invalid", "{0} is not sold: its data is not valid (the log lists the problems)."),
			Format.DisplayName.IsEmpty() ? FText::FromName(Format.FormatId) : Format.DisplayName);
		return EAquariaTankOffer::Invalid;
	}
	// Locked content is not sold (M20): the panel shows what unlocks it.
	const FAquariaUnlockView Lock = AquariaUnlockView::Make(Format.Unlock, &Simulation->GetProgression(), Simulation->GetObjectiveCatalog());
	if (!Lock.bUnlocked)
	{
		OutReason = FText::Format(LOCTEXT("Locked", "{0} is locked. {1}"), Format.DisplayName, Lock.Reason);
		return EAquariaTankOffer::Locked;
	}
	if (FindFreeSlot() == INDEX_NONE)
	{
		OutReason = FText::Format(LOCTEXT("RoomFull", "The room is full: it has space for {0} tanks besides its own, and they are all set up."), AquariaRoom::MaxBoughtTanks);
		return EAquariaTankOffer::RoomFull;
	}
	if (!AquariaEconomy::CanAfford(Simulation->GetEconomy(), Format.PriceCoins))
	{
		OutReason = AquariaPriceView::ShortOfCoins(Format.DisplayName, Format.PriceCoins, Simulation->GetEconomy().Funds);
		return EAquariaTankOffer::CannotAfford;
	}
	return EAquariaTankOffer::Available;
}

const UAquariaTankFormatDefinition* UAquariaRoomSubsystem::FindSoldFormat(FName FormatId) const
{
	const UAquariaTankFormatCatalog* Catalog = GetFormatCatalog();
	const UAquariaTankFormatDefinition* Format = Catalog ? Catalog->FindFormat(FormatId) : nullptr;
	TArray<FString> Errors;
	return Format && Format->Validate(Errors) ? Format : nullptr;
}

FAquariaTankSetup UAquariaRoomSubsystem::MakeBoughtSetup(const FAquariaTankSetup& RoomSetup, const UAquariaTankFormatDefinition& Format)
{
	FAquariaTankSetup Setup = RoomSetup;
	Setup.TankFormat = const_cast<UAquariaTankFormatDefinition*>(&Format);
	Setup.Geometry = Format.Geometry;
	// Filled with the room tank's source water, at the room's temperature (it has no heater).
	Setup.TemperatureC = FMath::Clamp(RoomSetup.Room.MeanTemperatureC, 0.0, 40.0);
	Setup.HeaterModel = nullptr;
	Setup.LightModel = nullptr;
	Setup.AirPumpModel = nullptr;
	Setup.AirPumpMode = EAquariaAirPumpMode::Off;
	Setup.FeederModel = nullptr;
	Setup.bFeederPowered = false;
	// A new filter: its bacteria have to grow, so the tank cycles before fish go in.
	Setup.InitialAobMaturity = 0.0;
	Setup.InitialNobMaturity = 0.0;
	Setup.Stocking.Reset();
	Setup.Scape.Reset();
	return Setup;
}

AAquariaTankActor* UAquariaRoomSubsystem::BeginSpawnTank(const FAquariaBoughtTank& Record, const UAquariaTankFormatDefinition& Format, const FAquariaTankSetup& Setup, FTransform& OutWhere)
{
	UWorld* World = GetWorld();
	AAquariaTankActor* Room = GetRoomTank();
	const UAquariaTankFormatCatalog* Catalog = GetFormatCatalog();
	if (!World || !Room)
	{
		return nullptr;
	}
	const double Spacing = AquariaRoom::GetSlotSpacingCm(Room->Setup.Geometry, Catalog ? Catalog->GetWidestOuterWidthCm() : 0.0);
	OutWhere = AquariaRoom::GetSlotTransform(Room->GetActorTransform(), Room->Setup.Geometry, Spacing, Record.Slot, Format.Geometry);
	AAquariaTankActor* Tank = World->SpawnActorDeferred<AAquariaTankActor>(AAquariaTankActor::StaticClass(), OutWhere, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Tank)
	{
		UE_LOG(LogAquaria, Error, TEXT("Room: could not spawn the tank for bought tank %s."), *Record.TankId.ToString());
		return nullptr;
	}
	if (!Tank->AssignSpawnedTankId(Record.TankId))
	{
		Tank->Destroy();
		return nullptr;
	}
	Tank->Setup = Setup;
	Tank->FeedPortionFractionOfDailyRation = Room->FeedPortionFractionOfDailyRation;
	Tank->MinFeedPortionMg = Room->MinFeedPortionMg;
	if (UAquariaFilterComponent* Filter = Tank->GetFilter())
	{
		Filter->FilterModel = Format.StarterFilter;
	}
	return Tank;
}

void UAquariaRoomSubsystem::FinishSpawnTank(AAquariaTankActor& Tank, const FAquariaBoughtTank& Record, const FTransform& Where)
{
	// Listed first, so the room never takes it for its own tank while it begins play.
	Spawned.Add(Record.TankId, &Tank);
	Tank.FinishSpawning(Where);
	if (!Tank.IsRunningInSimulation())
	{
		UE_LOG(LogAquaria, Error, TEXT("Room: bought tank %s (%s, slot %d) does not run; the log above says why. It stays bought, its state kept."),
			*Record.TankId.ToString(), *Record.FormatId.ToString(), Record.Slot);
	}
}

AAquariaTankActor* UAquariaRoomSubsystem::SpawnTank(const FAquariaBoughtTank& Record, const UAquariaTankFormatDefinition& Format, const FAquariaTankSetup& Setup)
{
	FTransform Where;
	AAquariaTankActor* Tank = BeginSpawnTank(Record, Format, Setup, Where);
	if (Tank)
	{
		FinishSpawnTank(*Tank, Record, Where);
	}
	return Tank;
}

AAquariaTankActor* UAquariaRoomSubsystem::BuyTank(FName FormatId, FText& OutReason)
{
	OutReason = FText::GetEmpty();
	UAquariaSimulationSubsystem* Simulation = GetSimulation();
	AAquariaTankActor* Room = GetRoomTank();
	const UAquariaTankFormatCatalog* Catalog = GetFormatCatalog();
	const UAquariaTankFormatDefinition* Format = Catalog ? Catalog->FindFormat(FormatId) : nullptr;
	if (!Format)
	{
		OutReason = LOCTEXT("NotSold", "The room does not sell that tank.");
		return nullptr;
	}
	if (GetOffer(*Format, OutReason) != EAquariaTankOffer::Available)
	{
		return nullptr;
	}
	const FAquariaTankState* RoomState = Simulation->FindTank(Room->GetActiveTankId());
	if (!RoomState)
	{
		OutReason = LOCTEXT("NoRoomState", "The room's own aquarium is not running, so no tank can be set up beside it.");
		return nullptr;
	}

	const FAquariaTankSetup Setup = MakeBoughtSetup(Room->Setup, *Format);
	TArray<FString> Errors;
	TArray<FString> Warnings;
	if (!AquariaTankSetup::Validate(Setup, Format->StarterFilter, Errors, Warnings, &Simulation->GetTuning()))
	{
		for (const FString& Error : Errors)
		{
			UE_LOG(LogAquaria, Error, TEXT("Room: a %s cannot be set up: %s"), *FormatId.ToString(), *Error);
		}
		OutReason = FText::Format(LOCTEXT("SetupInvalid", "A {0} cannot be set up in this room (the log says why)."), Format->DisplayName);
		return nullptr;
	}

	FAquariaBoughtTank Record;
	Record.TankId = FGuid::NewGuid();
	Record.FormatId = Format->FormatId;
	Record.Slot = FindFreeSlot();
	const FText Failed = FText::Format(LOCTEXT("BuyFailed", "A {0} could not be set up (the log says why); nothing was paid."), Format->DisplayName);
	// Built now, at the time the room's tanks have reached, as if it had always been in step with them.
	FAquariaTankState State = AquariaTankSetup::BuildInitialState(Record.TankId, Setup, *Format->StarterFilter, &Simulation->GetTuning());
	if (!FAquariaTankSimulator::StartAt(State, RoomState->SimTimeSeconds))
	{
		UE_LOG(LogAquaria, Error, TEXT("Room: the room's game time (%g s) is not valid, so a %s cannot be set up."), RoomState->SimTimeSeconds, *FormatId.ToString());
		OutReason = Failed;
		return nullptr;
	}
	// Its actor first, unstarted, so coins are never paid without a tank; it begins play once bought.
	FTransform Where;
	AAquariaTankActor* Tank = BeginSpawnTank(Record, *Format, Setup, Where);
	if (!Tank)
	{
		OutReason = Failed;
		return nullptr;
	}
	const FAquariaCharge Charge = AquariaPriceView::MakeCharge(EAquariaTransactionKind::Purchase, Format->DisplayName, Format->PriceCoins, Record.TankId);
	const EAquariaPurchaseResult Result = Simulation->BuyTank(Charge, MoveTemp(State));
	if (Result != EAquariaPurchaseResult::Done)
	{
		// It never began play, so destroying it leaves nothing behind.
		Tank->Destroy();
		OutReason = Result == EAquariaPurchaseResult::CannotAfford
			? AquariaPriceView::ShortOfCoins(Format->DisplayName, Format->PriceCoins, Simulation->GetEconomy().Funds)
			: Failed;
		return nullptr;
	}

	BoughtTanks.Add(Record);
	BoughtTanks.Sort([](const FAquariaBoughtTank& A, const FAquariaBoughtTank& B) { return A.Slot < B.Slot; });
	FinishSpawnTank(*Tank, Record, Where);
	UE_LOG(LogAquaria, Log, TEXT("Room: bought a %s (tank %s) for slot %d."), *FormatId.ToString(), *Record.TankId.ToString(), Record.Slot);
	OnRoomChanged.Broadcast();
	return Tank;
}

bool UAquariaRoomSubsystem::CheckLoad(const FAquariaSaveData& Data, TArray<FString>& OutErrors) const
{
	if (Data.BoughtTanks.IsEmpty())
	{
		return true;
	}
	const int32 ErrorsBefore = OutErrors.Num();
	const AAquariaTankActor* Room = GetRoomTank();
	if (!Room)
	{
		OutErrors.Add(TEXT("The save holds tanks bought for the room, but this world has no running aquarium to set them up beside."));
		return false;
	}
	TSet<FGuid> PlacedIds;
	for (TActorIterator<AAquariaTankActor> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && !Spawned.Contains(It->GetTankId()))
		{
			PlacedIds.Add(It->GetTankId());
		}
	}
	for (const FAquariaBoughtTank& Record : Data.BoughtTanks)
	{
		if (!FindSoldFormat(Record.FormatId))
		{
			OutErrors.Add(FString::Printf(TEXT("bought tank %s is a %s, a tank format this room does not sell (or whose data is not valid)."), *Record.TankId.ToString(), *Record.FormatId.ToString()));
		}
		if (PlacedIds.Contains(Record.TankId))
		{
			OutErrors.Add(FString::Printf(TEXT("bought tank %s has the id of a tank placed in the map."), *Record.TankId.ToString()));
		}
		// A tank never moves or changes format, so the same tank elsewhere is not this game's.
		const FAquariaBoughtTank* Current = FindBoughtTank(Record.TankId);
		if (Current && (Current->Slot != Record.Slot || Current->FormatId != Record.FormatId))
		{
			OutErrors.Add(FString::Printf(TEXT("bought tank %s stands in place %d as a %s here, but the save has it in place %d as a %s."),
				*Record.TankId.ToString(), Current->Slot, *Current->FormatId.ToString(), Record.Slot, *Record.FormatId.ToString()));
		}
	}
	return OutErrors.Num() == ErrorsBefore;
}

void UAquariaRoomSubsystem::TakeAway(const FAquariaBoughtTank& Record)
{
	if (AAquariaTankActor* Tank = FindSpawned(Record.TankId))
	{
		// Its EndPlay releases its tank with the state.
		Tank->Destroy();
	}
	Spawned.Remove(Record.TankId);
	// An actor that never ran left its state unowned.
	if (UAquariaSimulationSubsystem* Simulation = GetSimulation())
	{
		Simulation->RemoveUnownedTank(Record.TankId);
	}
}

void UAquariaRoomSubsystem::ApplyLoad(const FAquariaSaveData& Data, TArray<FString>& OutNotes)
{
	int32 Removed = 0;
	for (int32 Index = BoughtTanks.Num() - 1; Index >= 0; --Index)
	{
		const FAquariaBoughtTank Record = BoughtTanks[Index];
		if (!Data.BoughtTanks.ContainsByPredicate([&Record](const FAquariaBoughtTank& Saved) { return Saved.TankId == Record.TankId; }))
		{
			BoughtTanks.RemoveAt(Index);
			TakeAway(Record);
			++Removed;
		}
	}
	int32 Added = 0;
	const AAquariaTankActor* Room = GetRoomTank();
	for (const FAquariaBoughtTank& Record : Data.BoughtTanks)
	{
		// One already set up keeps its actor, which took the loaded state (OnTankReplaced).
		const UAquariaTankFormatDefinition* Format = FindSoldFormat(Record.FormatId);
		if (FindBoughtTank(Record.TankId) || !Room || !Format)
		{
			continue;
		}
		BoughtTanks.Add(Record);
		SpawnTank(Record, *Format, MakeBoughtSetup(Room->Setup, *Format));
		++Added;
	}
	BoughtTanks.Sort([](const FAquariaBoughtTank& A, const FAquariaBoughtTank& B) { return A.Slot < B.Slot; });
	if (Removed > 0)
	{
		OutNotes.Add(FString::Printf(TEXT("%d tank(s) bought after the save were taken away."), Removed));
	}
	if (Added > 0)
	{
		OutNotes.Add(FString::Printf(TEXT("%d bought tank(s) of the save were set up in the room."), Added));
	}
	if (Removed > 0 || Added > 0)
	{
		OnRoomChanged.Broadcast();
	}
}

#undef LOCTEXT_NAMESPACE
