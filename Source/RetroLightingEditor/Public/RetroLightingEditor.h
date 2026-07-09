#pragma once

#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"

class FRetroLightingEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

private:
	void RegisterMenus();

	FTSTicker::FDelegateHandle ViewModeTickerHandle;
};
