#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "Camera/AquariaOrbitCamera.h"
#include "AquariaCameraPawn.generated.h"

class AAquariaTankActor;
class FViewport;
class UCameraComponent;

/**
 * The player's view: orbits, pans and zooms around one aquarium (see FAquariaOrbitCamera for
 * the rules). At BeginPlay it frames the tank nearest to where it spawned. The player
 * controller turns input into calls on this pawn.
 *
 * The camera is placed directly from the orbit state each frame; the orbit limits already keep
 * it outside the glass, so no spring-arm collision is needed (which would also snap the camera
 * against the glass). The pawn has no collision and no movement component.
 */
UCLASS()
class AQUARIA_API AAquariaCameraPawn : public APawn
{
	GENERATED_BODY()

public:
	AAquariaCameraPawn();

	/** Horizontal field of view, degrees; the camera keeps it for every window shape. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "20", ClampMax = "120"))
	double HorizontalFovDeg = 55.0;

	/** Default view pitch, degrees (negative looks down). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "-60", ClampMax = "10"))
	double DefaultPitchDeg = -8.0;

	/** How fast the view follows input (per second); higher is snappier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Camera", meta = (ClampMin = "1", ClampMax = "60"))
	double SmoothingPerSec = 12.0;

	/** Reduced motion (M24): the view jumps to where it is sent instead of gliding there. */
	void SetReducedMotion(bool bInReducedMotion);
	bool IsReducedMotion() const { return bReducedMotion; }

	/** Frames Tank and snaps to its default view. Null clears the focus. */
	void FocusOnTank(AAquariaTankActor* Tank);

	AAquariaTankActor* GetFocusedTank() const { return FocusedTank.Get(); }

	void Orbit(double DeltaYawDeg, double DeltaPitchDeg);

	/**
	 * Pans by a mouse drag of DeltaPixels Mouse2D units (X right, Y up, as Enhanced Input reports
	 * them) in a viewport ViewportWidthPixels wide, moving the focus the other way: each unit is
	 * one view pixel at the focus distance. While a drag captures the mouse the cursor is hidden.
	 * For an ordinary mouse in a local session the units are then raw mouse counts, which match
	 * the cursor's pixels only without pointer acceleration (Windows' "Enhance pointer precision"
	 * is on by default). With absolute input (Remote Desktop, pen tablets) Unreal derives them
	 * from the cursor position, so there they are cursor pixels. A vertical drag moves
	 * the focus along world Z by the same share of the visible width, so on screen the scene moves
	 * cos(pitch) of the drag: about 1% less at the default -8 degrees, about a third of it at the
	 * -70 degree limit.
	 */
	void PanByPixels(const FVector2D& DeltaPixels, double ViewportWidthPixels);

	/** Pans the focus by fractions of the visible width (positive: right / up). */
	void PanByViewFraction(double RightFraction, double UpFraction);

	/** Positive steps move closer. */
	void Zoom(double Steps);

	/** Back to the default framing of the focused tank. */
	void ResetView();

	const FAquariaOrbitCamera& GetOrbitCamera() const { return OrbitCamera; }
	UCameraComponent* GetCamera() const { return Camera; }

	/** Orbit settings built from this pawn's properties. */
	FAquariaOrbitCameraSettings MakeOrbitSettings() const;

	/** How the camera sees a tank: focus box, keep-out box (glass and stand), floor, front. */
	static FAquariaOrbitCameraScene MakeScene(const AAquariaTankActor& Tank);

	/** Width / height of the game viewport, or 16:9 when there is none (headless). */
	double GetViewportAspectRatio() const;

	/** Width of the game viewport in pixels, or 1920 when there is none. */
	double GetViewportWidthPixels() const;

	/** The width drags are measured against for a viewport of this size (pixels): its width, or 1920 when it has none. */
	static double WidthForViewportSize(const FVector2D& ViewportSize);

	// AActor
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	AAquariaTankActor* FindNearestTank() const;
	void ApplyCurrentState();
	void HandleViewportResized(FViewport* Viewport, uint32 Unused);

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<USceneComponent> PivotRoot;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UCameraComponent> Camera;

	TWeakObjectPtr<AAquariaTankActor> FocusedTank;
	FAquariaOrbitCamera OrbitCamera;
	bool bReducedMotion = false;
	FDelegateHandle ViewportResizedHandle;
};
