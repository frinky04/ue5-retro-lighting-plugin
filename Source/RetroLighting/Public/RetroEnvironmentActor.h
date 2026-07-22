#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RetroEnvironmentActor.generated.h"

class UBillboardComponent;
class UTexture2D;
class UTextureCube;

UENUM(BlueprintType)
enum class ERetroSkyMode : uint8
{
	Procedural UMETA(DisplayName = "Procedural"),
	Cubemap UMETA(DisplayName = "Cubemap"),
	Equirectangular UMETA(DisplayName = "Equirectangular (2:1)"),
};

UENUM(BlueprintType)
enum class ERetroSkyFilter : uint8
{
	Bilinear UMETA(DisplayName = "Bilinear"),
	Nearest UMETA(DisplayName = "Nearest"),
};

UENUM(BlueprintType)
enum class ERetroFogMode : uint8
{
	Linear UMETA(DisplayName = "Linear"),
	Exponential UMETA(DisplayName = "Exponential"),
	ExponentialSquared UMETA(DisplayName = "Exponential Squared"),
};

/**
 * One-pass world sky and analytic fog for Retro Lighting.
 * Rotation orients the sky; actor Z is the optional height-fog base.
 * If several enabled environments exist, the first registered one wins.
 */
UCLASS(ClassGroup = (RetroLighting), meta = (DisplayName = "Retro Environment"))
class RETROLIGHTING_API ARetroEnvironment : public AActor
{
	GENERATED_BODY()

public:
	ARetroEnvironment();

	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment")
	bool bEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky")
	bool bSkyEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled", EditConditionHides))
	ERetroSkyMode SkyMode = ERetroSkyMode::Procedural;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled && SkyMode == ERetroSkyMode::Cubemap", EditConditionHides))
	TObjectPtr<UTextureCube> SkyCubemap;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled && SkyMode == ERetroSkyMode::Equirectangular", EditConditionHides))
	TObjectPtr<UTexture2D> SkyPanorama;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled && SkyMode == ERetroSkyMode::Procedural", EditConditionHides))
	FLinearColor ZenithColor = FLinearColor(0.02f, 0.025f, 0.04f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled && SkyMode == ERetroSkyMode::Procedural", EditConditionHides))
	FLinearColor HorizonColor = FLinearColor(0.08f, 0.09f, 0.12f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (ClampMin = "0.01", EditCondition = "bSkyEnabled && SkyMode == ERetroSkyMode::Procedural", EditConditionHides))
	float GradientExponent = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled", EditConditionHides))
	FLinearColor SkyTint = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (ClampMin = "0.0", EditCondition = "bSkyEnabled", EditConditionHides))
	float SkyIntensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Sky",
		meta = (EditCondition = "bSkyEnabled && SkyMode != ERetroSkyMode::Procedural", EditConditionHides))
	ERetroSkyFilter SkyFilter = ERetroSkyFilter::Bilinear;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog")
	bool bFogEnabled = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (EditCondition = "bFogEnabled", EditConditionHides))
	ERetroFogMode FogMode = ERetroFogMode::Exponential;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (EditCondition = "bFogEnabled", EditConditionHides))
	FLinearColor FogColor = FLinearColor(0.08f, 0.09f, 0.10f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (ClampMin = "0.0", EditCondition = "bFogEnabled", EditConditionHides))
	float StartDistance = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (ClampMin = "0.0", EditCondition = "bFogEnabled && FogMode == ERetroFogMode::Linear", EditConditionHides))
	float EndDistance = 10000.f;

	/** Dimensionless density: 1.0 reaches roughly 63% fog over 10,000 cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (ClampMin = "0.0", EditCondition = "bFogEnabled && FogMode != ERetroFogMode::Linear", EditConditionHides))
	float FogDensity = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog",
		meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bFogEnabled", EditConditionHides))
	float MaxOpacity = 0.95f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog|Height",
		meta = (EditCondition = "bFogEnabled", EditConditionHides))
	bool bHeightFogEnabled = false;

	/** Exponential density falloff per 1,000 cm above this actor's Z. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog|Height",
		meta = (ClampMin = "0.0", EditCondition = "bFogEnabled && bHeightFogEnabled", EditConditionHides))
	float HeightFalloff = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog|Sky",
		meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bSkyEnabled && bFogEnabled", EditConditionHides))
	float SkyFogAmount = 0.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Environment|Fog|Sky",
		meta = (ClampMin = "0.01", EditCondition = "bSkyEnabled && bFogEnabled", EditConditionHides))
	float SkyFogHorizonFalloff = 2.f;

	/** Resolves missing/unready texture inputs to Procedural. */
	ERetroSkyMode GetEffectiveSkyMode(bool bLogMissingTexture = true);

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
#endif

private:
	bool bWarnedMissingCubemap = false;
	bool bWarnedMissingPanorama = false;
};
