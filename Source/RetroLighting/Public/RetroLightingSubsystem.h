#pragma once

#include "CoreMinimal.h"
#include "RetroLightingChannel.h"
#include "RetroViewChannel.h"
#include "Subsystems/WorldSubsystem.h"
#include "RetroLightingSubsystem.generated.h"

class URetroLightComponent;
class ARetroSkylight;
class ARetroEnvironment;
class FRetroEnvironmentViewExtension;
class UMaterialParameterCollection;

/**
 * Per-world hub for retro lighting. Evaluates light styles at 10 Hz and
 * writes packed light data into this world's MPC_RetroLightData parameter
 * collection instance each tick (see RetroLightingChannel.h for the layout).
 * Materials rooted at the generated master read the collection directly, so
 * there is no per-material registration or MID wrapping — swapped materials
 * and dynamically spawned meshes are lit the moment they exist.
 */
UCLASS()
class RETROLIGHTING_API URetroLightingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	//~ USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	//~ FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableInEditor() const override { return true; }
	// Keep uploading while the game is paused so lights stay live for pause
	// menus and captures; styles/audio run off the same tick and keep animating.
	virtual bool IsTickableWhenPaused() const override { return true; }
	virtual TStatId GetStatId() const override;

	void RegisterLight(URetroLightComponent* Light);
	void UnregisterLight(URetroLightComponent* Light);
	void RegisterSkylight(ARetroSkylight* Skylight);
	void UnregisterSkylight(ARetroSkylight* Skylight);
	void RegisterEnvironment(ARetroEnvironment* Environment);
	void UnregisterEnvironment(ARetroEnvironment* Environment);
	bool HasActiveEnvironment();

	/**
	 * Render a view that sees a different set of retro lights than the main
	 * view: uploads light data for ViewMask (culled around ViewOrigin, with an
	 * optional global-ambient override), invokes RenderView, then synchronously
	 * restores main-view data so the frame's normal rendering is unaffected.
	 *
	 * RenderView must flush pending MPC updates before it renders anything —
	 * USceneCaptureComponent2D::CaptureScene() does (hack surface #5 in
	 * RetroLightingChannel.h). The engine's deferred capture path
	 * (bCaptureEveryFrame) renders outside this scope and must not be used
	 * with per-view lighting. Must not be called reentrantly.
	 */
	void RenderViewWithLighting(int32 ViewMask, const FVector& ViewOrigin,
		TOptional<FLinearColor> AmbientOverride, TFunctionRef<void()> RenderView);

#if WITH_EDITOR
	/** Set by the editor module when the active level viewport is in Unlit
	    view mode: editor worlds render fullbright (PIE/game unaffected). */
	static bool bEditorViewportUnlit;
#endif

private:
	/** Resolve (and layout-validate) the MPC_RetroLightData asset. */
	void ResolveCollection();
	/**
	 * Pack the enabled lights matching ViewMask and write them into this
	 * world's collection instance. Defaults describe the main view: culled
	 * around the last rendered view location, skylight/fallback ambient,
	 * stats updated. Captures pass their own mask/origin/ambient and leave
	 * the stat counters describing the main view.
	 */
	void UploadLightData(int32 ViewMask = RetroViewChannels::MainView,
		TOptional<FVector> ViewOriginOverride = {},
		TOptional<FLinearColor> AmbientOverride = {},
		bool bUpdateStats = true);
	/** Resolve fullbright, the override, the world's Retro Skylight, or the project fallback. */
	FLinearColor GetEffectiveGlobalAmbient(const TOptional<FLinearColor>& AmbientOverride);

	TArray<TWeakObjectPtr<URetroLightComponent>> RegisteredLights;
	TArray<TWeakObjectPtr<ARetroSkylight>> RegisteredSkylights;
	TArray<TWeakObjectPtr<ARetroEnvironment>> RegisteredEnvironments;
	TSharedPtr<FRetroEnvironmentViewExtension, ESPMode::ThreadSafe> EnvironmentViewExtension;

	/** The shared data-channel asset; each world writes to its own instance. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> LightDataCollection;

	/** Per-light slot-transition crossfade on the main view: ramps up while a
	    light holds a budget slot, down after it loses one (it lingers in the
	    reserved headroom slots while fading), removed at zero. A nonzero entry
	    also grants the hysteresis score bonus so slot holders win near-ties. */
	TMap<TWeakObjectPtr<URetroLightComponent>, float> SlotFades;
	/** DeltaTime banked by Tick for the next main-view upload's fade advance.
	    Consumed (zeroed) there so capture views and the post-capture restore
	    upload reproduce the frame's fades instead of advancing them again. */
	float PendingFadeDelta = 0.f;

	double StyleClock = 0.0;
	/** Reentrancy guard for RenderViewWithLighting. */
	bool bInPerViewRender = false;
	bool bWarnedTooManyLights = false;
	bool bWarnedMissingCollection = false;
	bool bWarnedMultipleSkylights = false;
	bool bWarnedMultipleEnvironments = false;
	/** Editor worlds re-scan lights on this cadence (safety net for editor
	    operations that miss OnRegister/OnUnregister); starts due immediately. */
	float EditorRescanCountdown = 0.f;

#if WITH_EDITOR
	/** Rebuilds RegisteredLights from the level so editor operations that miss
	    OnRegister/OnUnregister (undo/redo, some tools) can't leave the list
	    stale; also re-traces spotlight washes under moved geometry. */
	void RefreshEditorLights();
#endif

	void UpdateEnvironment();
	ARetroEnvironment* GetActiveEnvironment();

};
