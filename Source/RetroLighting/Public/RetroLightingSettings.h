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

	/**
	 * Lights whose edge (view distance minus radius) is beyond this are faded
	 * out and dropped from the light texture, freeing slots. 0 disables
	 * distance culling. When slots still overflow, the lights estimated
	 * brightest at the view win.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Dynamic Lights", meta = (ClampMin = "0.0"))
	float LightCullDistance = 8000.f;

	/** Width of the fade-to-zero band just inside LightCullDistance (prevents popping). */
	UPROPERTY(EditAnywhere, Config, Category = "Dynamic Lights", meta = (ClampMin = "1.0"))
	float LightFadeBand = 1500.f;

	/**
	 * Seconds for a light to fade in after winning a budget slot and fade out
	 * after losing one, so slot churn smears over time instead of popping.
	 * 0 = instant swaps. Never Cull lights ignore this.
	 */
	UPROPERTY(EditAnywhere, Config, Category = "Dynamic Lights", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float LightTransitionTime = 0.4f;

	/** Fallback ambient used when the world has no enabled Retro Skylight. */
	UPROPERTY(EditAnywhere, Config, Category = "Lighting")
	FLinearColor GlobalAmbient = FLinearColor::Black;
};
