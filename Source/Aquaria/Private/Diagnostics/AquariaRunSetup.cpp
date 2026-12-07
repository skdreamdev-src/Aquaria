#include "Diagnostics/AquariaRunSetup.h"

#include "AquariaEconomy.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Engine/World.h"
#include "Misc/Parse.h"
#include "Room/AquariaRoomSubsystem.h"
#include "Save/AquariaSaveData.h"
#include "Simulation/AquariaSimulationSubsystem.h"

bool AquariaRunSetup::ParseNumber(const TCHAR* CommandLine, const TCHAR* Key, double& OutValue, TArray<FString>& OutErrors)
{
	FString Text;
	if (!CommandLine || !FParse::Value(CommandLine, Key, Text))
	{
		return false;
	}
	Text.TrimStartAndEndInline();
	const double Value = Text.IsNumeric() ? FCString::Atod(*Text) : 0.0;
	if (!Text.IsNumeric() || !FMath::IsFinite(Value))
	{
		OutErrors.Add(FString::Printf(TEXT("-%s%s is not a number; keeping the default."), Key, *Text));
		return false;
	}
	OutValue = Value;
	return true;
}

int32 AquariaRunSetup::FillRoom(UWorld& World, int32 Tanks, TArray<FString>& OutNotes)
{
	UAquariaSimulationSubsystem* Simulation = World.GetSubsystem<UAquariaSimulationSubsystem>();
	UAquariaRoomSubsystem* Room = World.GetSubsystem<UAquariaRoomSubsystem>();
	if (!Simulation || !Room)
	{
		OutNotes.Add(TEXT("This world has no room or no simulation."));
		return 0;
	}
	Tanks = FMath::Clamp(Tanks, 1, 4);
	if (Room->GetTanks().Num() < Tanks)
	{
		// Coins and reputation enough to buy them.
		FAquariaSaveData Data = Simulation->CaptureSaveData();
		Data.Economy.Funds = 100000.0;
		Data.Economy.Reputation = AquariaEconomy::MaxReputation;
		Data.Progression.PeakReputation = AquariaEconomy::MaxReputation;
		FAquariaLoadReport Report;
		if (!Simulation->ApplySaveData(Data, Report))
		{
			OutNotes.Add(TEXT("Could not give the coins and reputation to buy aquariums."));
		}
		const UAquariaTankFormatCatalog* Catalog = Room->GetFormatCatalog();
		for (const UAquariaTankFormatDefinition* Format : Catalog ? Catalog->GetFormats() : TArray<const UAquariaTankFormatDefinition*>())
		{
			if (Format && Room->GetTanks().Num() < Tanks)
			{
				FText Reason;
				if (!Room->BuyTank(Format->FormatId, Reason))
				{
					OutNotes.Add(FString::Printf(TEXT("Could not buy %s: %s"), *Format->FormatId.ToString(), *Reason.ToString()));
				}
			}
		}
	}
	const int32 Held = Room->GetTanks().Num();
	if (Held < Tanks)
	{
		OutNotes.Add(FString::Printf(TEXT("The room holds %d aquarium(s), not the %d asked for."), Held, Tanks));
	}
	return Held;
}
