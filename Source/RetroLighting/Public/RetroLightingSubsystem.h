#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RetroLightingSubsystem.generated.h"

class AActor;
class UActorComponent;
class URetroLightComponent;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UTexture2D;
class FObjectPreSaveContext;

// KEEP IN SYNC: loop clamp in RetroLightingCommon.ush (RetroAccumulateDynamic)
#define MAX_RETRO_LIGHTS 64

// Rows of the light data texture. KEEP IN SYNC: layout in RetroLightingCommon.ush.
#define RETRO_LIGHT_TEXTURE_ROWS 4

/**
 * Per-world hub for retro lighting. Owns the transient light data texture
 * (MAX_RETRO_LIGHTS x RETRO_LIGHT_TEXTURE_ROWS, PF_A32B32G32R32F), evaluates light styles at 10 Hz,
 * uploads dynamic lights each tick, and distributes the texture + light count
 * to every registered MID.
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

	//~ UWorldSubsystem
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	//~ FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickableInEditor() const override { return true; }
	virtual TStatId GetStatId() const override;

	void RegisterLight(URetroLightComponent* Light);
	void UnregisterLight(URetroLightComponent* Light);

	/** Register a MID consumer; pushes RetroLightData/NumLights/GlobalAmbient immediately. */
	void RegisterMaterial(UMaterialInstanceDynamic* MID);

	/**
	 * Wrap every mesh material rooted at a retro master material in a MID and
	 * register it. Runs at BeginPlay for game worlds and on first tick for
	 * editor worlds; also callable after a bake.
	 */
	void SetupWorldMaterials();

	/** Whole-object ambient for dynamic objects — currently the settings GlobalAmbient floor. */
	FLinearColor SampleAmbient(const FVector& WorldPos) const;

#if WITH_EDITOR
	/** Set by the editor module when the active level viewport is in Unlit
	    view mode: editor worlds render fullbright (PIE/game unaffected). */
	static bool bEditorViewportUnlit;
#endif

private:
	void CreateLightDataTexture();
	void UploadLightData();
	void PushParametersToMID(UMaterialInstanceDynamic* MID) const;
	void SetupActorMaterials(AActor* Actor);
	void SetupMeshMaterials(UMeshComponent* MeshComponent);
	void OnActorSpawned(AActor* Actor);
	void OnRenderStateDirty(UActorComponent& Component);

	TArray<TWeakObjectPtr<URetroLightComponent>> RegisteredLights;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> RegisteredMIDs;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LightDataTexture;

	double StyleClock = 0.0;
	int32 LastNumLights = -1;
	FLinearColor LastGlobalAmbient = FLinearColor(ForceInit);
	bool bWarnedTooManyLights = false;
	/** Editor worlds re-scan for unwrapped retro materials on a cadence, and
	    editor events (property edits, actor adds, undo/redo) pull the next scan
	    forward so preview reacts near-instantly; starts due immediately. */
	float EditorSetupCountdown = 0.f;
	FDelegateHandle ActorSpawnedHandle;
	FDelegateHandle RenderStateDirtyHandle;

#if WITH_EDITOR
	/** Event-triggered scans wait this many ticks so editing tools (e.g.
	    Scythe) finish their own object/material updates first. */
	int32 PendingEditorScanTicks = 0;
#endif

#if WITH_EDITOR
	/** Shared handler for editor change events: schedule a prompt re-scan. */
	void OnEditorObjectChanged(UObject* Object);
	void OnObjectPreSave(UObject* Object, FObjectPreSaveContext SaveContext);
	/** Safety net, run with the 1 Hz editor rescan: rebuilds RegisteredLights
	    from the level so editor operations that miss OnRegister/OnUnregister
	    can't leave the list stale. */
	void RefreshEditorLights();

	FDelegateHandle PropertyChangedHandle;
	FDelegateHandle TransactedHandle;
	FDelegateHandle LevelActorAddedHandle;
	FDelegateHandle ObjectPreSaveHandle;
#endif

};
