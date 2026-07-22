#pragma once

#include "CoreMinimal.h"
#include "GlobalShader.h"
#include "RetroEnvironmentActor.h"
#include "RHIResources.h"
#include "SceneTexturesConfig.h"
#include "ShaderParameterStruct.h"

class ARetroEnvironment;

struct FRetroEnvironmentRenderSettings
{
	bool bActive = false;
	bool bSkyEnabled = false;
	bool bFogEnabled = false;
	bool bHeightFogEnabled = false;
	ERetroSkyMode SkyMode = ERetroSkyMode::Procedural;
	ERetroSkyFilter SkyFilter = ERetroSkyFilter::Bilinear;
	ERetroFogMode FogMode = ERetroFogMode::Exponential;
	FMatrix44f WorldToSky = FMatrix44f::Identity;
	FVector4f ZenithColor = FVector4f::Zero();
	FVector4f HorizonColor = FVector4f::Zero();
	FVector4f SkyTint = FVector4f(1.f, 1.f, 1.f, 1.f);
	FVector4f FogColor = FVector4f::Zero();
	float SkyIntensity = 1.f;
	float GradientExponent = 1.f;
	float SkyFogAmount = 0.f;
	float SkyFogHorizonFalloff = 2.f;
	float StartDistance = 0.f;
	float EndDistance = 1.f;
	float FogDensity = 0.f;
	float MaxOpacity = 1.f;
	float HeightBase = 0.f;
	float HeightFalloff = 0.f;
	FTextureReferenceRHIRef CubemapTexture;
	FTextureReferenceRHIRef PanoramaTexture;

	void Sanitize();
	bool operator==(const FRetroEnvironmentRenderSettings& Other) const;
	bool operator!=(const FRetroEnvironmentRenderSettings& Other) const { return !(*this == Other); }
};

FRetroEnvironmentRenderSettings MakeRetroEnvironmentRenderSettings(ARetroEnvironment* Environment);

class FRetroEnvironmentPS : public FGlobalShader
{
public:
	DECLARE_GLOBAL_SHADER(FRetroEnvironmentPS);
	SHADER_USE_PARAMETER_STRUCT(FRetroEnvironmentPS, FGlobalShader);

	BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
		SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters, View)
		SHADER_PARAMETER_STRUCT_INCLUDE(FSceneTextureShaderParameters, SceneTextures)
		SHADER_PARAMETER_RDG_TEXTURE(Texture2D, SceneColorTexture)
		SHADER_PARAMETER_SAMPLER(SamplerState, SceneColorSampler)
		SHADER_PARAMETER_TEXTURE(TextureCube, SkyCubemap)
		SHADER_PARAMETER_TEXTURE(Texture2D, SkyPanorama)
		SHADER_PARAMETER_SAMPLER(SamplerState, SkyPointSampler)
		SHADER_PARAMETER_SAMPLER(SamplerState, SkyBilinearSampler)
		SHADER_PARAMETER(FMatrix44f, WorldToSky)
		SHADER_PARAMETER(FVector4f, ZenithColor)
		SHADER_PARAMETER(FVector4f, HorizonColor)
		SHADER_PARAMETER(FVector4f, SkyTint)
		SHADER_PARAMETER(FVector4f, FogColor)
		SHADER_PARAMETER(FVector4f, SkyParameters)
		SHADER_PARAMETER(FVector4f, FogParameters)
		SHADER_PARAMETER(FVector4f, HeightParameters)
		SHADER_PARAMETER(uint32, SkyMode)
		SHADER_PARAMETER(uint32, FogMode)
		SHADER_PARAMETER(uint32, SkyFilter)
		SHADER_PARAMETER(uint32, SkyEnabled)
		SHADER_PARAMETER(uint32, FogEnabled)
		SHADER_PARAMETER(uint32, HeightFogEnabled)
		RENDER_TARGET_BINDING_SLOTS()
	END_SHADER_PARAMETER_STRUCT()

	static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& Parameters);
};
