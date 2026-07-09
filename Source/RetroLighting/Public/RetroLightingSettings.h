#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "RetroLightingSettings.generated.h"

/** Project settings for the RetroLighting plugin (Project Settings > Plugins > Retro Lighting). */
UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Retro Lighting"))
class RETROLIGHTING_API URetroLightingSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	URetroLightingSettings();

	//~ UDeveloperSettings
	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	/** Informational only in v1 — the actual cap is MAX_RETRO_LIGHTS (64); changing it requires a recompile. */
	UPROPERTY(VisibleAnywhere, Config, Category = "Dynamic Lights")
	int32 MaxDynamicLights = 64;

	/**
	 * Lights whose edge (view distance minus radius) is beyond this are faded
	 * out and dropped from the light texture, freeing slots. 0 disables
	 * distance culling. When slots still overflow, nearest lights win.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Dynamic Lights", meta = (ClampMin = "0.0"))
	float LightCullDistance = 8000.f;

	/** Width of the fade-to-zero band just inside LightCullDistance (prevents popping). */
	UPROPERTY(EditAnywhere, Config, Category = "Dynamic Lights", meta = (ClampMin = "1.0"))
	float LightFadeBand = 1500.f;

	/** Global ambient added everywhere at runtime (live-tunable). */
	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	FLinearColor GlobalAmbient = FLinearColor(0.03f, 0.03f, 0.035f);
};
