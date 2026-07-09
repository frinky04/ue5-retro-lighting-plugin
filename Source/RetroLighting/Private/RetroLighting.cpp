#include "RetroLighting.h"

#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "ShaderCore.h"

#define LOCTEXT_NAMESPACE "FRetroLightingModule"

DEFINE_LOG_CATEGORY(LogRetroLighting);

void FRetroLightingModule::StartupModule()
{
	// Expose Shaders/ as /Plugin/RetroLighting so material Custom nodes can
	// include the plugin's .ush files.
	TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("RetroLighting"));
	if (Plugin.IsValid())
	{
		const FString ShaderDir = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Shaders"));
		AddShaderSourceDirectoryMapping(TEXT("/Plugin/RetroLighting"), ShaderDir);
	}
	else
	{
		UE_LOG(LogRetroLighting, Error, TEXT("RetroLighting plugin not found; shader directory mapping not registered."));
	}
}

void FRetroLightingModule::ShutdownModule()
{
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FRetroLightingModule, RetroLighting)
