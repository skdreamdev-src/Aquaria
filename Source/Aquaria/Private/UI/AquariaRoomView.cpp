#include "UI/AquariaRoomView.h"

#include "AquariaCycling.h"
#include "AquariaSimTuning.h"
#include "AquariaTankState.h"
#include "AquariaWaterGuidance.h"
#include "Data/AquariaFilterModelDefinition.h"
#include "Data/AquariaTankFormatDefinition.h"
#include "Room/AquariaRoomLayout.h"
#include "Simulation/AquariaSimulationSubsystem.h"
#include "Tank/AquariaTankActor.h"
#include "UI/AquariaFilterView.h"
#include "UI/AquariaFinanceView.h"
#include "UI/AquariaUIFormat.h"

#define LOCTEXT_NAMESPACE "AquariaRoomView"

namespace AquariaRoomViewImpl
{
	using namespace AquariaUIFormat;

	FText TankName(const FAquariaRoomViewInput::FTank& Tank)
	{
		if (Tank.Format && !Tank.Format->DisplayName.IsEmpty())
		{
			return Tank.Format->DisplayName;
		}
		return Tank.Name.IsEmpty() ? LOCTEXT("UnnamedTank", "Aquarium") : Tank.Name;
	}

	FText Contents(const FAquariaTankState& State)
	{
		const int32 Fish = State.Fish.Num();
		const int32 Plants = State.Plants.Num();
		if (Fish == 0 && Plants == 0)
		{
			return LOCTEXT("Empty", "Empty: no fish or plants yet.");
		}
		return FText::Format(LOCTEXT("Contents", "{0} fish · {1} {1}|plural(one=plant,other=plants)"), FText::AsNumber(Fish), Plants);
	}
}

FText AquariaRoomView::CycledNotice(const EAquariaCycleStage* Before, const FAquariaCycleStatus& Now, bool bHasFish)
{
	const bool bWasCycling = Before && (*Before == EAquariaCycleStage::Ammonia || *Before == EAquariaCycleStage::Nitrite);
	if (!bWasCycling || !Now.IsCycled())
	{
		return FText::GetEmpty();
	}
	return bHasFish
		? LOCTEXT("TankCycledStocked", "The filter has cycled: its bacteria keep up with the fish's waste.")
		: LOCTEXT("TankCycledEmpty", "The filter has cycled: ammonia and nitrite read safe while it is fed. Add fish a few at a time; the Species panel says how many its bacteria take.");
}

EAquariaCycleStage AquariaRoomView::NotedStage(const EAquariaCycleStage* Before, EAquariaCycleStage Now)
{
	const bool bWasCycling = Before && (*Before == EAquariaCycleStage::Ammonia || *Before == EAquariaCycleStage::Nitrite);
	return Now == EAquariaCycleStage::CatchingUp && bWasCycling ? *Before : Now;
}

FText AquariaRoomView::CyclingText(const FAquariaCycleStatus& Status, bool bHasFish, const FAquariaSimTuning& Tuning)
{
	using namespace AquariaUIFormat;
	const FText Way = Percent(Status.GetProgress());
	const FText Food = Number(Tuning.CyclingFoodMgPerDay, 0);
	if (Status.Stage != EAquariaCycleStage::NoMedia && !Status.bFiltering)
	{
		return LOCTEXT("CycleFilterStopped", "Its filter is not running: its bacteria convert nothing until it runs again (Filtration panel).");
	}
	switch (Status.Stage)
	{
	case EAquariaCycleStage::Ammonia:
	case EAquariaCycleStage::Nitrite:
		if (bHasFish)
		{
			return FText::Format(LOCTEXT("CyclingStocked", "Its filter is still cycling ({0} of the way): watch ammonia and nitrite, and feed lightly."), Way);
		}
		return Status.Stage == EAquariaCycleStage::Ammonia
			? FText::Format(LOCTEXT("CyclingEmpty", "Cycling ({0} of the way): fish wait until its filter's bacteria have grown. Feed it about {1} mg of food a day, as if it held fish, by hand or with an automatic feeder: the food rots to ammonia, which the bacteria live on."), Way, Food)
			: FText::Format(LOCTEXT("CyclingEmptyNitrite", "Cycling ({0} of the way): the bacteria that turn ammonia into nitrite have grown, and those that turn nitrite into nitrate follow. Keep feeding it about {1} mg of food a day; nitrite reads high until they catch up."), Way, Food);
	case EAquariaCycleStage::CatchingUp:
		return bHasFish
			? LOCTEXT("CatchingUpStocked", "Ammonia or nitrite reads high: its bacteria are catching up with more waste than they had. Feed lightly, and see the Water panel.")
			: FText::Format(LOCTEXT("CatchingUpEmpty", "Nearly cycled: its bacteria have grown, but ammonia or nitrite still reads high. Keep feeding it about {0} mg of food a day, and add fish once both read safe (Water panel)."), Food);
	case EAquariaCycleStage::Cycled:
		return bHasFish
			? FText::GetEmpty()
			: LOCTEXT("CycledEmpty", "Cycled: its bacteria take the waste it is fed. Add fish a few at a time, and keep feeding it until they come: the Species panel says how many its bacteria take.");
	case EAquariaCycleStage::NoMedia:
	default:
		return FText::GetEmpty();
	}
}

FText AquariaRoomView::SizeText(const FAquariaTankGeometry& Geometry)
{
	using namespace AquariaUIFormat;
	return FText::Format(LOCTEXT("Size", "{0} × {1} × {2} cm · {3} L"), Compact(Geometry.InteriorWidthCm, 1), Compact(Geometry.InteriorDepthCm, 1),
		Compact(Geometry.InteriorHeightCm, 1), FText::AsNumber(FMath::RoundToInt64(Geometry.GetWaterVolumeL())));
}

FAquariaRoomView AquariaRoomView::Build(const FAquariaRoomViewInput& Input)
{
	using namespace AquariaRoomViewImpl;
	FAquariaRoomView View;
	View.bHasRoom = Input.bHasRoom;
	const FAquariaSimTuning Tuning = Input.Tuning ? *Input.Tuning : FAquariaSimTuning();
	const FAquariaWaterGuidance Guidance = Input.Guidance ? *Input.Guidance : FAquariaWaterGuidance();
	if (!Input.bHasRoom)
	{
		View.Summary = LOCTEXT("NoRoom", "The room's own aquarium is not running, so no tank can be set up beside it.");
		return View;
	}

	int32 ViewedIndex = INDEX_NONE;
	for (const FAquariaRoomViewInput::FTank& Tank : Input.Tanks)
	{
		FAquariaRoomTankView& Entry = View.Tanks.AddDefaulted_GetRef();
		Entry.TankId = Tank.TankId;
		Entry.Name = TankName(Tank);
		Entry.Size = SizeText(Tank.Geometry);
		Entry.Place = Tank.Slot == 0 ? LOCTEXT("RoomTank", "The room's own aquarium.")
			: FText::Format(LOCTEXT("BoughtTank", "Bought; it stands in place {0} beside the room's own."), FText::AsNumber(Tank.Slot));
		Entry.bViewed = Input.ViewedTankId.IsValid() && Tank.TankId == Input.ViewedTankId;
		if (Tank.State)
		{
			Entry.Contents = Contents(*Tank.State);
			Entry.Cycling = AquariaRoomView::CyclingText(AquariaCycling::Assess(*Tank.State, Tuning, Guidance), !Tank.State->Fish.IsEmpty(), Tuning);
		}
		else
		{
			Entry.Contents = LOCTEXT("NotRunning", "Not running.");
		}
		if (Entry.bViewed)
		{
			ViewedIndex = View.Tanks.Num() - 1;
		}
	}

	const int32 Free = FMath::Max(0, Input.FreeSlots);
	View.Summary = Free > 0
		? FText::Format(LOCTEXT("Summary", "{0} {0}|plural(one=aquarium,other=aquariums) in the room; space for {1} more."), View.Tanks.Num(), Free)
		: FText::Format(LOCTEXT("SummaryFull", "{0} {0}|plural(one=aquarium,other=aquariums) in the room; it has no space for more."), View.Tanks.Num());
	// The chip shows once there is a choice of aquariums: several, or some to buy.
	if (View.Tanks.IsValidIndex(ViewedIndex) && (View.Tanks.Num() > 1 || !Input.Offers.IsEmpty()))
	{
		const FAquariaRoomTankView& Viewed = View.Tanks[ViewedIndex];
		View.Chip = View.Tanks.Num() > 1
			? FText::Format(LOCTEXT("ChipOf", "{0} · {1} of {2}"), Viewed.Name, FText::AsNumber(ViewedIndex + 1), FText::AsNumber(View.Tanks.Num()))
			: Viewed.Name;
		View.ChipTooltip = View.Tanks.Num() > 1
			? FText::Format(LOCTEXT("ChipTipOf", "{0}, {1}. Page Up and Page Down switch between the room's aquariums; the Tanks panel lists them and sells more."), Viewed.Name, Viewed.Size)
			: FText::Format(LOCTEXT("ChipTip", "{0}, {1}. The Tanks panel sells more aquariums to set up beside it."), Viewed.Name, Viewed.Size);
	}

	for (const FAquariaRoomViewInput::FOffer& Offer : Input.Offers)
	{
		if (!Offer.Format)
		{
			continue;
		}
		const UAquariaTankFormatDefinition& Format = *Offer.Format;
		FAquariaRoomFormatView& Entry = View.Formats.AddDefaulted_GetRef();
		Entry.FormatId = Format.FormatId;
		Entry.Name = Format.DisplayName.IsEmpty() ? AquariaUIFormat::NameFromId(Format.FormatId) : Format.DisplayName;
		Entry.Size = SizeText(Format.Geometry);
		Entry.Description = Format.Description;
		Entry.CareNotes = Format.CareNotes;
		if (const UAquariaFilterModelDefinition* Filter = Format.StarterFilter.Get())
		{
			const FText FilterName = Filter->DisplayName.IsEmpty() ? AquariaUIFormat::NameFromId(Filter->GetModelId()) : Filter->DisplayName;
			Entry.Filter = FText::Format(LOCTEXT("Filter", "Comes with a new {0} ({1}, rated for {2} L): its bacteria have to grow before fish go in."),
				AquariaUIFormat::MidSentence(FilterName), AquariaUIFormat::MidSentence(AquariaFilterView::FilterTypeLabel(Filter->FilterType)),
				FText::AsNumber(FMath::RoundToInt64(Filter->Spec.RatedTankVolumeL)));
		}
		Entry.Offer = Offer.Offer;
		Entry.bCanBuy = Offer.Offer == EAquariaTankOffer::Available;
		Entry.Reason = Entry.bCanBuy ? FText::GetEmpty() : Offer.Reason;
		Entry.BuyLabel = FText::Format(LOCTEXT("BuyLabel", "Buy · {0}"), AquariaFinanceView::Coins(Format.PriceCoins));
		Entry.BuyTooltip = Entry.bCanBuy
			? FText::Format(LOCTEXT("BuyTip", "Buy a {0} for {1} and set it up beside the room's aquariums: filled with the room's water, its filter running, with no heater, light, fish or plants yet. There is no refund."),
				Entry.Name, AquariaFinanceView::Coins(Format.PriceCoins))
			: Entry.Reason;
	}

	View.Notes.Add(LOCTEXT("NoteCycle", "A new aquarium's filter has no bacteria yet. Run it for some days, watching ammonia and nitrite in the Water panel, before adding fish."));
	View.Notes.Add(LOCTEXT("NoteEquip", "It comes with its filter only: install a heater, a light and the rest from the Equipment panel while it is in view."));
	View.Notes.Add(LOCTEXT("NotePay", "Every aquarium with fish earns its own day's pay at midnight, so a new one pays once fish live in it."));
	return View;
}

FAquariaRoomViewInput AquariaRoomView::Gather(const UAquariaRoomSubsystem& Room, const UAquariaSimulationSubsystem& Simulation, const AAquariaTankActor* Viewed)
{
	FAquariaRoomViewInput Input;
	Input.bHasRoom = Room.GetRoomTank() != nullptr;
	// From the room's records, so a bought tank whose actor is missing still takes its space.
	Input.FreeSlots = FMath::Max(0, AquariaRoom::MaxBoughtTanks - Room.GetBoughtTanks().Num());
	// Stable ids: a tank that is not running (no active id) or runs under a temporary one is still told apart.
	Input.ViewedTankId = Viewed ? Viewed->GetTankId() : FGuid();
	Input.Tuning = &Simulation.GetTuning();
	Input.Guidance = &Simulation.GetWaterGuidance();
	if (!Input.bHasRoom)
	{
		return Input;
	}
	for (const AAquariaTankActor* Tank : Room.GetTanks())
	{
		FAquariaRoomViewInput::FTank& Entry = Input.Tanks.AddDefaulted_GetRef();
		Entry.TankId = Tank->GetTankId();
		Entry.Name = FText::FromString(Tank->GetActorNameOrLabel());
		Entry.Format = Room.FindFormatOf(*Tank);
		Entry.Geometry = Tank->Setup.Geometry;
		Entry.State = Tank->IsRunningInSimulation() ? Simulation.FindTank(Tank->GetActiveTankId()) : nullptr;
		const FAquariaBoughtTank* Record = Room.FindBoughtTank(Tank->GetTankId());
		Entry.Slot = Record ? Record->Slot : 0;
	}
	if (const UAquariaTankFormatCatalog* Catalog = Room.GetFormatCatalog())
	{
		for (const UAquariaTankFormatDefinition* Format : Catalog->GetFormats())
		{
			if (Format)
			{
				FAquariaRoomViewInput::FOffer& Offer = Input.Offers.AddDefaulted_GetRef();
				Offer.Format = Format;
				Offer.Offer = Room.GetOffer(*Format, Offer.Reason);
			}
		}
	}
	return Input;
}

#undef LOCTEXT_NAMESPACE
