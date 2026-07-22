#include "RetroEnvironmentShader.h"

#include "DataDrivenShaderPlatformInfo.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Math/RotationMatrix.h"

IMPLEMENT_GLOBAL_SHADER(FRetroEnvironmentPS, "/Plugin/RetroLighting/RetroEnvironment.usf", "RetroEnvironmentPS", SF_Pixel);

namespace
{
	FVector4f ToFloat4(const FLinearColor& Color)
	{
		return FVector4f(Color.R, Color.G, Color.B, Color.A);
	}
}

bool FRetroEnvironmentRenderSettings::operator==(const FRetroEnvironmentRenderSettings& Other) const
{
	return bActive == Other.bActive &&
		bSkyEnabled == Other.bSkyEnabled &&
		bFogEnabled == Other.bFogEnabled &&
		bHeightFogEnabled == Other.bHeightFogEnabled &&
		SkyMode == Other.SkyMode &&
		SkyFilter == Other.SkyFilter &&
		FogMode == Other.FogMode &&
		WorldToSky == Other.WorldToSky &&
		ZenithColor == Other.ZenithColor &&
		HorizonColor == Other.HorizonColor &&
		SkyTint == Other.SkyTint &&
		FogColor == Other.FogColor &&
		SkyIntensity == Other.SkyIntensity &&
		GradientExponent == Other.GradientExponent &&
		SkyFogAmount == Other.SkyFogAmount &&
		SkyFogHorizonFalloff == Other.SkyFogHorizonFalloff &&
		StartDistance == Other.StartDistance &&
		EndDistance == Other.EndDistance &&
		FogDensity == Other.FogDensity &&
		MaxOpacity == Other.MaxOpacity &&
		HeightBase == Other.HeightBase &&
		HeightFalloff == Other.HeightFalloff &&
		CubemapTexture == Other.CubemapTexture &&
		PanoramaTexture == Other.PanoramaTexture;
}

void FRetroEnvironmentRenderSettings::Sanitize()
{
	bActive = bActive && (bSkyEnabled || bFogEnabled);
	bHeightFogEnabled = bFogEnabled && bHeightFogEnabled;
	SkyIntensity = FMath::Max(SkyIntensity, 0.f);
	GradientExponent = FMath::Max(GradientExponent, 0.01f);
	SkyFogAmount = FMath::Clamp(SkyFogAmount, 0.f, 1.f);
	SkyFogHorizonFalloff = FMath::Max(SkyFogHorizonFalloff, 0.01f);
	StartDistance = FMath::Max(StartDistance, 0.f);
	EndDistance = FMath::Max(EndDistance, StartDistance + 1.f);
	FogDensity = FMath::Max(FogDensity, 0.f);
	MaxOpacity = FMath::Clamp(MaxOpacity, 0.f, 1.f);
	HeightFalloff = FMath::Max(HeightFalloff, 0.f);
}

FRetroEnvironmentRenderSettings MakeRetroEnvironmentRenderSettings(ARetroEnvironment* Environment)
{
	FRetroEnvironmentRenderSettings Result;
	if (!IsValid(Environment) || !Environment->bEnabled)
	{
		return Result;
	}

	Result.bSkyEnabled = Environment->bSkyEnabled;
	Result.bFogEnabled = Environment->bFogEnabled;
	Result.bActive = Result.bSkyEnabled || Result.bFogEnabled;
	Result.bHeightFogEnabled = Result.bFogEnabled && Environment->bHeightFogEnabled;
	Result.SkyMode = Environment->GetEffectiveSkyMode();
	Result.SkyFilter = Environment->SkyFilter;
	Result.FogMode = Environment->FogMode;
	Result.WorldToSky = FMatrix44f(FInverseRotationMatrix(Environment->GetActorRotation()));
	Result.ZenithColor = ToFloat4(Environment->ZenithColor);
	Result.HorizonColor = ToFloat4(Environment->HorizonColor);
	Result.SkyTint = ToFloat4(Environment->SkyTint);
	Result.FogColor = ToFloat4(Environment->FogColor);
	Result.SkyIntensity = Environment->SkyIntensity;
	Result.GradientExponent = Environment->GradientExponent;
	Result.SkyFogAmount = Environment->SkyFogAmount;
	Result.SkyFogHorizonFalloff = Environment->SkyFogHorizonFalloff;
	Result.StartDistance = Environment->StartDistance;
	Result.EndDistance = Environment->EndDistance;
	Result.FogDensity = Environment->FogDensity;
	Result.MaxOpacity = Environment->MaxOpacity;
	Result.HeightBase = static_cast<float>(Environment->GetActorLocation().Z);
	Result.HeightFalloff = Environment->HeightFalloff;

	if (Result.SkyMode == ERetroSkyMode::Cubemap && Environment->SkyCubemap)
	{
		Result.CubemapTexture = Environment->SkyCubemap->TextureReference.TextureReferenceRHI;
	}
	else if (Result.SkyMode == ERetroSkyMode::Equirectangular && Environment->SkyPanorama)
	{
		Result.PanoramaTexture = Environment->SkyPanorama->TextureReference.TextureReferenceRHI;
	}
	Result.Sanitize();
	return Result;
}

bool FRetroEnvironmentPS::ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters)
{
	return !IsMobilePlatform(Parameters.Platform) &&
		IsFeatureLevelSupported(Parameters.Platform, ERHIFeatureLevel::SM5);
}
