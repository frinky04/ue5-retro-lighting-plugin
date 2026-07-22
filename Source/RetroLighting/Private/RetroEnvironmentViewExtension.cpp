#include "RetroEnvironmentViewExtension.h"

#include "CommonRenderResources.h"
#include "GlobalRenderResources.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphEvent.h"
#include "RenderGraphUtils.h"
#include "RHIStaticStates.h"
#include "ScreenPass.h"

DECLARE_GPU_STAT_NAMED(RetroEnvironment, TEXT("RetroEnvironment"));

FRetroEnvironmentViewExtension::FRetroEnvironmentViewExtension(const FAutoRegister& AutoRegister, UWorld* World)
	: FWorldSceneViewExtension(AutoRegister, World)
{
}

void FRetroEnvironmentViewExtension::UpdateSettings_GameThread(const FRetroEnvironmentRenderSettings& NewSettings)
{
	check(IsInGameThread());
	if (NewSettings == LastSubmittedSettings)
	{
		return;
	}

	LastSubmittedSettings = NewSettings;
	TSharedRef<FRetroEnvironmentViewExtension, ESPMode::ThreadSafe> Self =
		StaticCastSharedRef<FRetroEnvironmentViewExtension>(AsShared());
	ENQUEUE_RENDER_COMMAND(UpdateRetroEnvironmentSettings)(
		[Self, NewSettings](FRHICommandListImmediate&)
		{
			Self->RenderThreadSettings = NewSettings;
		});
}

void FRetroEnvironmentViewExtension::SubscribeToPostProcessingPass(EPostProcessingPass Pass,
	const FSceneView& View, FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled)
{
	check(IsInRenderingThread());
	if (Pass != EPostProcessingPass::BeforeDOF || !RenderThreadSettings.bActive ||
		View.GetFeatureLevel() < ERHIFeatureLevel::SM5 || IsMobilePlatform(View.GetShaderPlatform()))
	{
		return;
	}

	InOutPassCallbacks.Add(FPostProcessingPassDelegate::CreateRaw(
		this, &FRetroEnvironmentViewExtension::Render_RenderThread));
}

FScreenPassTexture FRetroEnvironmentViewExtension::Render_RenderThread(FRDGBuilder& GraphBuilder,
	const FSceneView& View, const FPostProcessMaterialInputs& Inputs)
{
	check(IsInRenderingThread());
	const FScreenPassTexture SceneColor = FScreenPassTexture::CopyFromSlice(
		GraphBuilder, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
	if (!SceneColor.IsValid() || !Inputs.SceneTextures.SceneTextures)
	{
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	const FScreenPassRenderTarget Output = FScreenPassRenderTarget::CreateFromInput(
		GraphBuilder, SceneColor, ERenderTargetLoadAction::ENoAction, TEXT("RetroEnvironmentOutput"));
	const FScreenPassTextureViewport InputViewport(SceneColor);
	const FScreenPassTextureViewport OutputViewport(Output);

	const FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(View.GetFeatureLevel());
	const TShaderMapRef<FScreenPassVS> VertexShader(ShaderMap);
	const TShaderMapRef<FRetroEnvironmentPS> PixelShader(ShaderMap);
	FRetroEnvironmentPS::FParameters* Parameters = GraphBuilder.AllocParameters<FRetroEnvironmentPS::FParameters>();

	FRHITexture* CubemapRHI = RenderThreadSettings.CubemapTexture.IsValid()
		? RenderThreadSettings.CubemapTexture->GetReferencedTexture() : nullptr;
	FRHITexture* PanoramaRHI = RenderThreadSettings.PanoramaTexture.IsValid()
		? RenderThreadSettings.PanoramaTexture->GetReferencedTexture() : nullptr;
	Parameters->View = View.ViewUniformBuffer;
	Parameters->SceneTextures = Inputs.SceneTextures;
	Parameters->SceneColorTexture = SceneColor.Texture;
	Parameters->SceneColorSampler = TStaticSamplerState<SF_Point, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	Parameters->SkyCubemap = CubemapRHI ? CubemapRHI : GBlackTextureCube->TextureRHI.GetReference();
	Parameters->SkyPanorama = PanoramaRHI ? PanoramaRHI : GBlackTexture->TextureRHI.GetReference();
	Parameters->SkyPointSampler = TStaticSamplerState<SF_Point, AM_Wrap, AM_Clamp, AM_Clamp>::GetRHI();
	Parameters->SkyBilinearSampler = TStaticSamplerState<SF_Bilinear, AM_Wrap, AM_Clamp, AM_Clamp>::GetRHI();
	Parameters->WorldToSky = RenderThreadSettings.WorldToSky;
	Parameters->ZenithColor = RenderThreadSettings.ZenithColor;
	Parameters->HorizonColor = RenderThreadSettings.HorizonColor;
	Parameters->SkyTint = RenderThreadSettings.SkyTint;
	Parameters->FogColor = RenderThreadSettings.FogColor;
	Parameters->SkyParameters = FVector4f(
		RenderThreadSettings.SkyIntensity,
		RenderThreadSettings.GradientExponent,
		RenderThreadSettings.SkyFogAmount,
		RenderThreadSettings.SkyFogHorizonFalloff);
	Parameters->FogParameters = FVector4f(
		RenderThreadSettings.StartDistance,
		RenderThreadSettings.EndDistance,
		RenderThreadSettings.FogDensity,
		RenderThreadSettings.MaxOpacity);
	Parameters->HeightParameters = FVector4f(
		RenderThreadSettings.HeightBase,
		RenderThreadSettings.HeightFalloff,
		0.f,
		0.f);
	Parameters->SkyMode = static_cast<uint32>(RenderThreadSettings.SkyMode);
	Parameters->FogMode = static_cast<uint32>(RenderThreadSettings.FogMode);
	Parameters->SkyFilter = static_cast<uint32>(RenderThreadSettings.SkyFilter);
	Parameters->SkyEnabled = RenderThreadSettings.bSkyEnabled ? 1u : 0u;
	Parameters->FogEnabled = RenderThreadSettings.bFogEnabled ? 1u : 0u;
	Parameters->HeightFogEnabled = RenderThreadSettings.bHeightFogEnabled ? 1u : 0u;
	Parameters->RenderTargets[0] = Output.GetRenderTargetBinding();

	RDG_GPU_STAT_SCOPE(GraphBuilder, RetroEnvironment);
	AddDrawScreenPass(
		GraphBuilder,
		RDG_EVENT_NAME("RetroEnvironment"),
		View,
		OutputViewport,
		InputViewport,
		VertexShader,
		PixelShader,
		Parameters);

	return Output;
}
