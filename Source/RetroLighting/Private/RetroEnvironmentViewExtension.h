#pragma once

#include "RetroEnvironmentShader.h"
#include "SceneViewExtension.h"

class FRetroEnvironmentViewExtension final : public FWorldSceneViewExtension
{
public:
	FRetroEnvironmentViewExtension(const FAutoRegister& AutoRegister, UWorld* World);

	void UpdateSettings_GameThread(const FRetroEnvironmentRenderSettings& NewSettings);

	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View,
		FPostProcessingPassDelegateArray& InOutPassCallbacks, bool bIsPassEnabled) override;

private:
	FScreenPassTexture Render_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& View,
		const FPostProcessMaterialInputs& Inputs);

	FRetroEnvironmentRenderSettings LastSubmittedSettings;
	FRetroEnvironmentRenderSettings RenderThreadSettings;
};
