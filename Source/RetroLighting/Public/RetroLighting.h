#pragma once

#include "Modules/ModuleManager.h"
#include "Logging/LogMacros.h"

RETROLIGHTING_API DECLARE_LOG_CATEGORY_EXTERN(LogRetroLighting, Log, All);

class FRetroLightingModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
