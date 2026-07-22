#pragma once

#include "CoreMinimal.h"
#include "Components/SceneCaptureComponent2D.h"
#include "RetroViewChannel.h"
#include "RetroSceneCapture2D.generated.h"

/**
 * Scene capture that can see a different set of retro lights than the main
 * view. Each capture swaps per-view light data into the world's MPC, renders,
 * and restores main-view data before the frame's normal rendering — so lights
 * on other view channels (and the ambient override) exist only in this
 * capture's output. Typical use: a night-vision camcorder whose IR lamp is a
 * plain RetroLightComponent on Channel1 with MainView cleared.
 *
 * Captures must go through CaptureRetroScene() (the tick does this when
 * Capture Every Frame (Retro) is on). The engine's own auto-capture paths
 * (bCaptureEveryFrame / bCaptureOnMovement) render outside the light-data
 * swap and are force-disabled.
 */
UCLASS(ClassGroup = (RetroLighting), meta = (BlueprintSpawnableComponent, DisplayName = "Retro Scene Capture 2D"))
class RETROLIGHTING_API URetroSceneCapture2D : public USceneCaptureComponent2D
{
	GENERATED_BODY()

public:
	URetroSceneCapture2D();

	/**
	 * Which retro light view channels this capture renders. Default = Main
	 * View + Channel 1: everything the player sees, plus channel-1-only
	 * lights (e.g. IR illuminators). Clear Main View for a view that ONLY
	 * sees special lights.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Lighting",
		meta = (Bitmask, BitmaskEnum = "/Script/RetroLighting.ERetroViewChannel"))
	int32 ViewChannels;

	/** Capture through CaptureRetroScene() every frame this component ticks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Lighting",
		meta = (DisplayName = "Capture Every Frame (Retro)"))
	bool bRetroCaptureEveryFrame = true;

	/**
	 * Cap on the tick-driven capture rate, in captures per second; 0 = every
	 * frame. The render target simply holds its last image between captures —
	 * a low cap (10-15) reads as cheap camcorder hardware and saves the
	 * capture's full render cost on the skipped frames. Manual
	 * CaptureRetroScene() calls ignore the cap.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Lighting",
		meta = (ClampMin = "0.0", ClampMax = "240.0", EditCondition = "bRetroCaptureEveryFrame", DisplayName = "Max Capture FPS"))
	float MaxCaptureFPS = 0.f;

	/** Replace the global ambient for this capture only (sensor gain). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Lighting", meta = (InlineEditConditionToggle))
	bool bOverrideGlobalAmbient = false;

	/**
	 * Global ambient this capture sees instead of the skylight/fallback —
	 * uniform sensor gain, independent of any IR light. Fullbright debug
	 * modes still win.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Lighting",
		meta = (EditCondition = "bOverrideGlobalAmbient", DisplayName = "Global Ambient Override"))
	FLinearColor GlobalAmbientOverride = FLinearColor(0.06f, 0.06f, 0.06f);

	/**
	 * Capture now with this component's view-channel lighting and ambient
	 * override; main-view light data is restored before returning.
	 */
	UFUNCTION(BlueprintCallable, Category = "Retro Lighting")
	void CaptureRetroScene();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** The engine auto-capture paths bypass the light-data swap; keep them off. */
	void EnforceManualCapture();

	bool bWarnedAutoCapture = false;
	bool bWarnedNonFinalCaptureSource = false;

	/** Time accrued toward the next throttled capture (MaxCaptureFPS > 0). */
	float TimeSinceLastCapture = 0.f;
};
