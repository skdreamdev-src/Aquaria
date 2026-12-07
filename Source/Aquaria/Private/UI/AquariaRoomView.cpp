#include "UI/AquariaRoomView.h"

#include "AquariaFiltration.h"
#include "AquariaTankState.h"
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

	/** The least mature filter's bacteria, 0..1, or 1 when the tank has no biological media. */
	double LeastMaturity(const FAquariaTankState& State)
	{
		double Least = 1.0;
		for (const FAquariaFilterState& Filter : State.Filters)
		{
			const bool bHasBio = Filter.MediaSlots.ContainsByPredicate([](const FAquariaMediaSlotState& Slot) { return Slot.BioCapacityMgNPerDay > 0.0; });
			if (bHasBio)
			{
				Least = FMath::Min(Least, FAquariaFiltration::GetBiologicalMaturity(Filter));
			}
		}
		return FMath::Clamp(Least, 0.0, 1.0);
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
			const double Maturity = LeastMaturity(*Tank.State);
			if (Maturity < AquariaFilterView::EstablishedMaturity)
			{
				Entry.Cycling = Tank.State->Fish.IsEmpty()
					? FText::Format(LOCTEXT("CyclingEmpty", "Its filter is still cycling ({0} of its bacteria grown): add fish once it is established."), AquariaUIFormat::Percent(Maturity))
					: FText::Format(LOCTEXT("CyclingStocked", "Its filter is still cycling ({0} of its bacteria grown): watch ammonia and nitrite, and feed lightly."), AquariaUIFormat::Percent(Maturity));
			}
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
