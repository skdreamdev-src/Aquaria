#include "Effects/AquariaWaterEffectsComponent.h"

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Effects/AquariaCaustics.h"
#include "Engine/GameInstance.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Settings/AquariaSettingsSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogAquariaEffects, Log, All);

const FName UAquariaWaterEffectsComponent::SwayParameter(TEXT("Sway"));
const FLinearColor UAquariaWaterEffectsComponent::CausticsTint(0.9f, 0.97f, 1.0f);
const FLinearColor UAquariaWaterEffectsComponent::MoteColor(0.78f, 0.74f, 0.62f);
const FVector2D UAquariaWaterEffectsComponent::CausticsFirstWay(0.8, 0.6);
const FVector2D UAquariaWaterEffectsComponent::CausticsSecondWay(-0.6, 0.75);

static_assert(AquariaWaterEffects::MaxMotes == FAquariaMoteField::MaxMotes, "The specks asked for can all be drawn");
static_assert(AquariaWaterEffects::MaxBubbleRate == FAquariaBubbleStream::MaxRate, "The bubbles' rate asked for can be drawn");

namespace AquariaWaterEffectsComponentImpl
{
	/** The engine sphere is 100 cm across. */
	constexpr double MeshSizeCm = 100.0;
	/** The ripples' decal reaches this far below the water, onto the substrate... */
	constexpr double BelowWaterCm = 8.0;
	/** ...and keeps this far in from the glass. */
	constexpr double InsideGlassCm = 0.5;
	const TCHAR* const PatternParameter = TEXT("Pattern");
	const TCHAR* const StrengthParameter = TEXT("Strength");
	const TCHAR* const SpeedParameter = TEXT("Speed");
	const TCHAR* const TilesParameter = TEXT("Tiles");
	const TCHAR* const TintParameter = TEXT("Tint");
	const TCHAR* const BrightnessParameter = TEXT("Brightness");
	const TCHAR* const OffsetParameter = TEXT("Offset");
	const TCHAR* const WaysParameter = TEXT("Ways");

	/** Within one tile: the pattern repeats every tile, so a drift's whole tiles change nothing. */
	double WrapTile(double Tiles)
	{
		return FMath::IsFinite(Tiles) ? Tiles - FMath::FloorToDouble(Tiles) : 0.0;
	}

	/** Writes a tile into a mip, as sRGB BGRA8, so the material reads back the pattern's linear light. */
	void WriteMip(FTexture2DMipMap& Mip, const TArray<float>& Pattern)
	{
		Mip.BulkData.Lock(LOCK_READ_WRITE);
		uint8* Bytes = static_cast<uint8*>(Mip.BulkData.Realloc(static_cast<int64>(Pattern.Num()) * 4));
		for (int32 Index = 0; Index < Pattern.Num(); ++Index)
		{
			const FColor Texel = FLinearColor(Pattern[Index], Pattern[Index], Pattern[Index], 1.0f).ToFColor(/*bSRGB*/ true);
			Bytes[4 * Index + 0] = Texel.B;
			Bytes[4 * Index + 1] = Texel.G;
			Bytes[4 * Index + 2] = Texel.R;
			Bytes[4 * Index + 3] = Texel.A;
		}
		Mip.BulkData.Unlock();
	}

	/** The pattern as a texture, with its mips down to 1 x 1, each the mean of the one above in linear light. */
	UTexture2D* MakePatternTexture(uint32 Seed)
	{
		int32 Size = AquariaCaustics::PatternSize;
		TArray<float> Pattern = AquariaCaustics::MakePattern(Size, Seed);
		UTexture2D* Texture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, TEXT("AquariaCausticsPattern"));
		FTexturePlatformData* Data = Texture ? Texture->GetPlatformData() : nullptr;
		if (!Data || Data->Mips.Num() != 1)
		{
			return nullptr;
		}
		WriteMip(Data->Mips[0], Pattern);
		while (Size > 1)
		{
			Pattern = AquariaCaustics::HalveTile(Pattern, Size);
			Size /= 2;
			FTexture2DMipMap* Mip = new FTexture2DMipMap(Size, Size, 1);
			Data->Mips.Add(Mip);
			WriteMip(*Mip, Pattern);
		}
		Texture->SRGB = true;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->Filter = TF_Trilinear;
		Texture->UpdateResource();
		return Texture;
	}

	/** One pattern for every aquarium (AquariaCaustics::SharedSeed): made once, while any aquarium holds it. */
	UTexture2D* GetSharedPattern()
	{
		static TWeakObjectPtr<UTexture2D> Shared;
		if (!Shared.IsValid())
		{
			Shared = MakePatternTexture(AquariaCaustics::SharedSeed);
		}
		return Shared.Get();
	}

	/**
	 * Draws Transforms, with Drawn (what was drawn before, which this updates) as each instance's
	 * previous transform, so the renderer has their motion. A new count draws them afresh, with no
	 * motion for that frame. The instances' render data is updated in place: their proxy is not rebuilt.
	 */
	void Redraw(UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Transforms, TArray<FTransform>& Drawn)
	{
		if (!Mesh)
		{
			return;
		}
		if (Transforms.Num() != Mesh->GetInstanceCount() || Drawn.Num() != Transforms.Num())
		{
			Mesh->ClearInstances();
			// ClearInstances keeps the previous transforms: turning them off empties them, and back on
			// takes the new instances' own.
			Mesh->SetHasPerInstancePrevTransforms(false);
			if (Transforms.Num() > 0)
			{
				Mesh->AddInstances(Transforms, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ false, /*bUpdateNavigation*/ false);
			}
			Mesh->SetHasPerInstancePrevTransforms(true);
		}
		else if (Transforms.Num() > 0)
		{
			Mesh->BatchUpdateInstancesTransforms(0, Transforms, Drawn, /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ false, /*bTeleport*/ false);
		}
		Drawn = Transforms;
	}
}

UAquariaWaterEffectsComponent::UAquariaWaterEffectsComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = false;
	CausticsMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Aquaria/Effects/M_AquariaCaustics.M_AquariaCaustics")));
	MotionCollection = TSoftObjectPtr<UMaterialParameterCollection>(FSoftObjectPath(TEXT("/Game/Aquaria/Art/Materials/MPC_AquariaMotion.MPC_AquariaMotion")));
}

void UAquariaWaterEffectsComponent::SetTargets(UInstancedStaticMeshComponent* InMotes, UInstancedStaticMeshComponent* InBubbles, UDecalComponent* InCaustics)
{
	MotesMesh = InMotes;
	BubblesMesh = InBubbles;
	CausticsDecal = InCaustics;
	// Drawn afresh at the next redraw.
	DrawnMotes.Reset();
	DrawnBubbles.Reset();
}

void UAquariaWaterEffectsComponent::StartEffects(uint32 InSeed, const FAquariaWaterEffectsPlaces& InPlaces, const FAquariaWaterEffectLevels& InLevels)
{
	using namespace AquariaWaterEffectsComponentImpl;
	Seed = InSeed;
	bStarted = true;
	if (CausticsDecal && !CausticsInstance)
	{
		if (UMaterialInterface* Material = CausticsMaterial.LoadSynchronous())
		{
			CausticsDecal->SetDecalMaterial(Material);
			CausticsInstance = CausticsDecal->CreateDynamicMaterialInstance();
			CausticsPattern = GetSharedPattern();
			if (CausticsInstance)
			{
				CausticsInstance->SetTextureParameterValue(PatternParameter, CausticsPattern);
				CausticsInstance->SetVectorParameterValue(TintParameter, CausticsTint);
				CausticsInstance->SetScalarParameterValue(BrightnessParameter, CausticsBrightness);
				CausticsInstance->SetVectorParameterValue(WaysParameter, FLinearColor(static_cast<float>(CausticsFirstWay.X), static_cast<float>(CausticsFirstWay.Y),
					static_cast<float>(CausticsSecondWay.X), static_cast<float>(CausticsSecondWay.Y)));
			}
		}
		else if (!bWarnedNoMaterial)
		{
			bWarnedNoMaterial = true;
			UE_LOG(LogAquariaEffects, Warning, TEXT("%s: no caustics material at %s (Scripts/Editor/BuildEffects.py builds it); the light's ripples are not drawn."),
				*GetPathName(), *CausticsMaterial.ToString());
		}
	}
	Places = InPlaces;
	Motes.Configure(Places.Water, HashCombine(Seed, 1u));
	if (Places.bHasStone)
	{
		Bubbles.Configure(Places.Stone, Places.Water.Max.Z, Places.bStoneInTube, HashCombine(Seed, 2u));
	}
	else
	{
		Bubbles.Clear();
	}
	PlaceCaustics();
	if (const UWorld* World = GetWorld())
	{
		if (UGameInstance* GameInstance = World->GetGameInstance())
		{
			if (UAquariaSettingsSubsystem* Settings = GameInstance->GetSubsystem<UAquariaSettingsSubsystem>())
			{
				if (!BoundSettings.IsValid())
				{
					BoundSettings = Settings;
					SettingsChangedHandle = Settings->OnSettingsChanged.AddUObject(this, &UAquariaWaterEffectsComponent::HandleSettingsChanged);
				}
				bReducedMotion = Settings->GetSettings().bReducedMotion;
			}
		}
	}
	UpdatePlantSway();
	ApplyLevels(InLevels);
}

void UAquariaWaterEffectsComponent::StopEffects()
{
	if (UAquariaSettingsSubsystem* Settings = BoundSettings.Get())
	{
		Settings->OnSettingsChanged.Remove(SettingsChangedHandle);
	}
	BoundSettings.Reset();
	SettingsChangedHandle.Reset();
	bStarted = false;
	Motes.Configure(Places.Water, HashCombine(Seed, 1u));
	Bubbles.Clear();
	DrawMotes();
	DrawBubbles();
	if (CausticsDecal)
	{
		CausticsDecal->SetVisibility(false);
	}
	UpdateTicking();
}

void UAquariaWaterEffectsComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopEffects();
	Super::EndPlay(EndPlayReason);
}

void UAquariaWaterEffectsComponent::PlaceEffects(const FAquariaWaterEffectsPlaces& InPlaces, const FAquariaWaterEffectLevels& InLevels)
{
	const FAquariaWaterEffectsPlaces Old = Places;
	Places = InPlaces;
	// The levels first, so a stream moved fills its column at the new rate.
	Levels = InLevels;
	if (!bStarted)
	{
		return;
	}
	if (!Places.Water.Equals(Old.Water))
	{
		// A new water: the specks start afresh in it.
		Motes.Configure(Places.Water, HashCombine(Seed, 1u));
	}
	Motes.SetCount(Levels.Motes);
	Motes.SetCirculation(Levels.Circulation, Places.TopFlowDirection);
	if (Places.bHasStone != Old.bHasStone || !Places.Stone.Equals(Old.Stone) || Places.bStoneInTube != Old.bStoneInTube || Places.Water.Max.Z != Old.Water.Max.Z)
	{
		if (Places.bHasStone)
		{
			Bubbles.SetRate(Levels.BubbleRate);
			Bubbles.Configure(Places.Stone, Places.Water.Max.Z, Places.bStoneInTube, HashCombine(Seed, 2u));
		}
		else
		{
			Bubbles.Clear();
		}
	}
	else
	{
		Bubbles.SetRate(Places.bHasStone ? Levels.BubbleRate : 0.0);
	}
	PlaceCaustics();
	UpdateCaustics();
	DrawMotes();
	DrawBubbles();
	UpdateTicking();
}

void UAquariaWaterEffectsComponent::ApplyLevels(const FAquariaWaterEffectLevels& InLevels)
{
	Levels = InLevels;
	if (!bStarted)
	{
		return;
	}
	Motes.SetCount(Levels.Motes);
	Motes.SetCirculation(Levels.Circulation, Places.TopFlowDirection);
	Bubbles.SetRate(Places.bHasStone ? Levels.BubbleRate : 0.0);
	UpdateCaustics();
	DrawMotes();
	DrawBubbles();
	UpdateTicking();
}

void UAquariaWaterEffectsComponent::ApplySettings(const FAquariaSettings& Settings)
{
	bReducedMotion = Settings.bReducedMotion;
	UpdateCaustics();
	UpdatePlantSway();
}

void UAquariaWaterEffectsComponent::UpdatePlantSway()
{
	// The world's value: every aquarium's component sets the same one, from the same setting.
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	if (!LoadedMotionCollection)
	{
		LoadedMotionCollection = MotionCollection.LoadSynchronous();
	}
	UMaterialParameterCollectionInstance* Instance = LoadedMotionCollection ? World->GetParameterCollectionInstance(LoadedMotionCollection) : nullptr;
	if ((!Instance || !Instance->SetScalarParameterValue(SwayParameter, GetPlantSway())) && !bWarnedNoMotion)
	{
		bWarnedNoMotion = true;
		UE_LOG(LogAquariaEffects, Warning, TEXT("%s: no %s in the motion collection %s (Scripts/Editor/ImportArt.py makes it); the plants sway even under reduced motion."),
			*GetPathName(), *SwayParameter.ToString(), *MotionCollection.ToString());
	}
}

void UAquariaWaterEffectsComponent::HandleSettingsChanged(const FAquariaSettings& Settings)
{
	ApplySettings(Settings);
}

void UAquariaWaterEffectsComponent::Advance(double Seconds)
{
	if (!bStarted)
	{
		return;
	}
	Motes.Advance(Seconds);
	Bubbles.Advance(Seconds);
	DrawMotes();
	DrawBubbles();
	UpdateTicking();
}

void UAquariaWaterEffectsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Advance(DeltaTime);
}

void UAquariaWaterEffectsComponent::DrawMotes()
{
	using namespace AquariaWaterEffectsComponentImpl;
	// Between their last two steps, so they glide whatever the frame rate.
	const double Blend = Motes.GetBlend();
	Scratch.Reset();
	for (const FAquariaMoteField::FMote& Mote : Motes.GetMotes())
	{
		Scratch.Add(FTransform(FQuat::Identity, FMath::Lerp(Mote.Previous, Mote.Position, Blend), FVector(Mote.SizeCm * Mote.Fade / MeshSizeCm)));
	}
	Redraw(MotesMesh, Scratch, DrawnMotes);
}

void UAquariaWaterEffectsComponent::DrawBubbles()
{
	using namespace AquariaWaterEffectsComponentImpl;
	const double Blend = Bubbles.GetBlend();
	Scratch.Reset();
	for (const FAquariaBubbleStream::FBubble& Bubble : Bubbles.GetBubbles())
	{
		Scratch.Add(FTransform(FQuat::Identity, FMath::Lerp(Bubble.Previous, Bubble.Position, Blend), FVector(Bubble.SizeCm / MeshSizeCm)));
	}
	Redraw(BubblesMesh, Scratch, DrawnBubbles);
}

void UAquariaWaterEffectsComponent::PlaceCaustics()
{
	using namespace AquariaWaterEffectsComponentImpl;
	if (!CausticsDecal)
	{
		return;
	}
	const FVector Size = Places.Water.GetSize();
	const FVector Center = Places.Water.GetCenter();
	// Pitched down, the decal projects along -Z; its Y stays the tank's Y and its Z becomes the tank's X.
	CausticsDecal->SetRelativeLocation(FVector(Center.X, Center.Y, Center.Z - 0.5 * BelowWaterCm));
	CausticsDecal->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
	CausticsDecal->DecalSize = FVector(0.5 * (Size.Z + BelowWaterCm), FMath::Max(0.5 * Size.Y - InsideGlassCm, 0.0), FMath::Max(0.5 * Size.X - InsideGlassCm, 0.0));
	CausticsDecal->MarkRenderStateDirty();
}

float UAquariaWaterEffectsComponent::GetCausticsStrength() const
{
	return bStarted ? CausticsOpacity * FMath::Clamp(Levels.Caustics, 0.0f, 1.0f) : 0.0f;
}

float UAquariaWaterEffectsComponent::GetCausticsSpeed() const
{
	// Tiles a second. Reduced motion stills them.
	return bStarted && !bReducedMotion ? CausticsDriftCmPerS * FMath::Clamp(Levels.SurfaceMotion, 0.0f, 1.0f) / CausticsTileCm : 0.0f;
}

FVector4 UAquariaWaterEffectsComponent::GetCausticsDrift(double Time) const
{
	const double Drift = Time * static_cast<double>(SetSpeed);
	return FVector4(Drift * CausticsFirstWay.X + CausticsOffset.X, Drift * CausticsFirstWay.Y + CausticsOffset.Y,
		Drift * CausticsSecondWay.X + CausticsOffset.Z, Drift * CausticsSecondWay.Y + CausticsOffset.W);
}

void UAquariaWaterEffectsComponent::UpdateCaustics()
{
	using namespace AquariaWaterEffectsComponentImpl;
	if (!CausticsDecal)
	{
		return;
	}
	const float Strength = GetCausticsStrength();
	CausticsDecal->SetVisibility(bStarted && CausticsInstance && Strength > 0.0f);
	if (CausticsInstance)
	{
		// The decal's U runs along its Z (the tank's X), its V along its Y.
		const FVector Extent = CausticsDecal->DecalSize;
		CausticsInstance->SetScalarParameterValue(StrengthParameter, Strength);
		const float Speed = GetCausticsSpeed();
		if (Speed != SetSpeed)
		{
			// Carry the drift on from where it is now: the material's time does not restart.
			const UWorld* World = GetWorld();
			const double Change = (World ? World->GetTimeSeconds() : 0.0) * (static_cast<double>(SetSpeed) - static_cast<double>(Speed));
			CausticsOffset = FVector4(
				WrapTile(CausticsOffset.X + Change * CausticsFirstWay.X), WrapTile(CausticsOffset.Y + Change * CausticsFirstWay.Y),
				WrapTile(CausticsOffset.Z + Change * CausticsSecondWay.X), WrapTile(CausticsOffset.W + Change * CausticsSecondWay.Y));
			SetSpeed = Speed;
		}
		CausticsInstance->SetScalarParameterValue(SpeedParameter, SetSpeed);
		CausticsInstance->SetVectorParameterValue(OffsetParameter, FLinearColor(static_cast<float>(CausticsOffset.X), static_cast<float>(CausticsOffset.Y),
			static_cast<float>(CausticsOffset.Z), static_cast<float>(CausticsOffset.W)));
		CausticsInstance->SetVectorParameterValue(TilesParameter, FLinearColor(static_cast<float>(2.0 * Extent.Z / CausticsTileCm), static_cast<float>(2.0 * Extent.Y / CausticsTileCm), 0.0f, 0.0f));
	}
}

void UAquariaWaterEffectsComponent::UpdateTicking()
{
	const UWorld* World = GetWorld();
	const bool bMoving = bStarted && World && World->IsGameWorld()
		&& (!Motes.GetMotes().IsEmpty() || !Bubbles.GetBubbles().IsEmpty() || (Bubbles.HasStone() && Bubbles.GetRate() > 0.0));
	if (IsComponentTickEnabled() != bMoving)
	{
		SetComponentTickEnabled(bMoving);
	}
}
