#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Save/AquariaSaveData.h"
#include "Tank/AquariaTankSetup.h"
#include "AquariaRoomSubsystem.generated.h"

class AAquariaTankActor;
class UAquariaSimulationSubsystem;
class UAquariaTankFormatCatalog;
class UAquariaTankFormatDefinition;

/** Broadcast when the room's tanks change: one bought, or a load set up or took away bought tanks. */
DECLARE_MULTICAST_DELEGATE(FAquariaOnRoomChanged);

/** Whether a tank format can be bought now (M23), for the Tanks panel. */
enum class EAquariaTankOffer : uint8
{
	/** It can be bought. */
	Available,
	/** The room's own aquarium is not running, so nothing is set up beside it. */
	NoRoom,
	/** Its data does not validate (the log says why), so it is not sold. */
	Invalid,
	/** The player has not unlocked it yet. */
	Locked,
	/** Every slot of the room holds a bought tank. */
	RoomFull,
	/** The funds do not cover its price. */
	CannotAfford
};

/**
 * The room the aquariums stand in (M23). Its own tank is the one placed in the map (the lowest id
 * of the placed tanks that run in the simulation); its setup's tank format catalog is what the
 * room sells, and the player's tanks stand beside it (AquariaRoom::GetSlotTransform).
 *
 * A bought tank is a new tank of the format: the format's geometry and starter filter (new, its
 * bacteria unseeded, so it cycles before fish go in), the room tank's source water at the room's
 * temperature, its catalogs and room, and nothing else: no heater, light, air pump or feeder, no
 * fish and no aquascape. Its state is built at the room's game time and bought through
 * UAquariaSimulationSubsystem::BuyTank, then a tank actor is spawned for it, which acquires it.
 *
 * Bought tanks are saved (FAquariaSaveData::BoughtTanks, version 16): a load spawns those the save
 * holds and takes away those it does not, their state with them, so a load never leaves a tank
 * bought after the save. Game and PIE worlds only.
 */
UCLASS()
class AQUARIA_API UAquariaRoomSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The placed tank the room is laid out around, or null. */
	AAquariaTankActor* GetRoomTank() const;

	/** The formats the room sells: its tank's setup's TankFormatCatalog, or null. */
	const UAquariaTankFormatCatalog* GetFormatCatalog() const;

	/** The room's tanks in order: its own, then the bought ones by slot (each that is spawned). */
	TArray<AAquariaTankActor*> GetTanks() const;

	/** The tanks bought, by slot. */
	const TArray<FAquariaBoughtTank>& GetBoughtTanks() const { return BoughtTanks; }

	/** The bought tank with this id, or null. */
	const FAquariaBoughtTank* FindBoughtTank(const FGuid& TankId) const;

	/** The format of a bought tank, or null (for the room's own tank, its setup's TankFormat). */
	const UAquariaTankFormatDefinition* FindFormatOf(const AAquariaTankActor& Tank) const;

	/** The lowest free slot, 1..AquariaRoom::MaxBoughtTanks, or INDEX_NONE when the room is full. */
	int32 FindFreeSlot() const;

	/** Whether Format can be bought now; OutReason says why not (empty when it can). */
	EAquariaTankOffer GetOffer(const UAquariaTankFormatDefinition& Format, FText& OutReason) const;

	/** The format of the room's catalog with this id, if its data validates (it is sold); null otherwise. */
	const UAquariaTankFormatDefinition* FindSoldFormat(FName FormatId) const;

	/**
	 * Buys a tank of the format the room sells and sets it up in the lowest free slot. Returns the
	 * new tank, or null with OutReason (nothing bought): unknown, invalid or locked format, a full
	 * room, too few coins, or a setup that does not validate. Its actor is spawned before anything
	 * is paid and destroyed, unstarted, if the purchase is refused, so coins never go without a tank.
	 * A tank bought that then does not run (IsRunningInSimulation; the log says why) stays bought,
	 * its state kept and saved. Broadcasts OnRoomChanged.
	 */
	AAquariaTankActor* BuyTank(FName FormatId, FText& OutReason);

	/** The setup a bought tank of Format gets, from the room tank's (see the class comment). */
	static FAquariaTankSetup MakeBoughtSetup(const FAquariaTankSetup& RoomSetup, const UAquariaTankFormatDefinition& Format);

	/**
	 * Checks a save's bought tanks against this room before it loads: the room has its own tank,
	 * sells every format they name (FindSoldFormat), none of them has a placed tank's id, and one
	 * bought in this session too stands in the same place as the same format. Appends one message
	 * per problem; returns true if the save's tanks can be set up.
	 */
	bool CheckLoad(const FAquariaSaveData& Data, TArray<FString>& OutErrors) const;

	/**
	 * After a save's simulation state loaded (UAquariaSimulationSubsystem::ApplySaveData): takes away
	 * the bought tanks the save does not hold (their state with them), then spawns those it holds
	 * that are missing, which take their loaded state; tanks are matched by id, and one the save
	 * holds that is already set up keeps its actor, which takes the loaded state. Call only after
	 * CheckLoad passed. Appends what changed to OutNotes; broadcasts OnRoomChanged if anything did.
	 */
	void ApplyLoad(const FAquariaSaveData& Data, TArray<FString>& OutNotes);

	FAquariaOnRoomChanged OnRoomChanged;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	UAquariaSimulationSubsystem* GetSimulation() const;
	AAquariaTankActor* FindSpawned(const FGuid& TankId) const;
	/** Spawns the tank of a bought tank, deferred (it has not begun play): null if it cannot. OutWhere is its transform. */
	AAquariaTankActor* BeginSpawnTank(const FAquariaBoughtTank& Record, const UAquariaTankFormatDefinition& Format, const FAquariaTankSetup& Setup, FTransform& OutWhere);
	/** Finishes spawning a tank from BeginSpawnTank: it begins play and acquires its tank's state. */
	void FinishSpawnTank(AAquariaTankActor& Tank, const FAquariaBoughtTank& Record, const FTransform& Where);
	AAquariaTankActor* SpawnTank(const FAquariaBoughtTank& Record, const UAquariaTankFormatDefinition& Format, const FAquariaTankSetup& Setup);
	void TakeAway(const FAquariaBoughtTank& Record);

	TArray<FAquariaBoughtTank> BoughtTanks;

	/** The actor spawned for each bought tank. */
	TMap<FGuid, TWeakObjectPtr<AAquariaTankActor>> Spawned;
};
