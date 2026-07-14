#pragma once

#include "CoreMinimal.h"
#include "RetroLightingChannel.h"
#include "Subsystems/WorldSubsystem.h"
#include "RetroLightingSubsystem.generated.h"

class URetroLightComponent;
class ARetroSkylight;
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
	virtual TStatId GetStatId() const override;

	void RegisterLight(URetroLightComponent* Light);
	void UnregisterLight(URetroLightComponent* Light);
	void RegisterSkylight(ARetroSkylight* Skylight);
	void UnregisterSkylight(ARetroSkylight* Skylight);

#if WITH_EDITOR
	/** Set by the editor module when the active level viewport is in Unlit
	    view mode: editor worlds render fullbright (PIE/game unaffected). */
	static bool bEditorViewportUnlit;
#endif

private:
	/** Resolve (and layout-validate) the MPC_RetroLightData asset. */
	void ResolveCollection();
	/** Pack the enabled lights and write them into this world's collection instance. */
	void UploadLightData();
	/** Resolve fullbright, the world's Retro Skylight, or the project fallback. */
	FLinearColor GetEffectiveGlobalAmbient();

	TArray<TWeakObjectPtr<URetroLightComponent>> RegisteredLights;
	TArray<TWeakObjectPtr<ARetroSkylight>> RegisteredSkylights;

	/** The shared data-channel asset; each world writes to its own instance. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> LightDataCollection;

	double StyleClock = 0.0;
	bool bWarnedTooManyLights = false;
	bool bWarnedMissingCollection = false;
	bool bWarnedMultipleSkylights = false;
	/** Editor worlds re-scan lights on this cadence (safety net for editor
	    operations that miss OnRegister/OnUnregister); starts due immediately. */
	float EditorRescanCountdown = 0.f;

#if WITH_EDITOR
	/** Rebuilds RegisteredLights from the level so editor operations that miss
	    OnRegister/OnUnregister (undo/redo, some tools) can't leave the list
	    stale; also re-traces spotlight washes under moved geometry. */
	void RefreshEditorLights();
#endif

};
