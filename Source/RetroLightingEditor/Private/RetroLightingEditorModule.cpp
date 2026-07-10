#include "RetroLightingEditor.h"

#include "RetroLightingSubsystem.h"
#include "RetroMaterialFactory.h"

#include "HAL/IConsoleManager.h"
#include "LevelEditorViewport.h"
#include "Styling/AppStyle.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "FRetroLightingEditorModule"

static TAutoConsoleVariable<int32> CVarRetroFullbrightInUnlit(
	TEXT("RetroLighting.FullbrightInUnlit"),
	1,
	TEXT("1 = editor worlds render retro materials fullbright while the active viewport is in Unlit view mode."),
	ECVF_Default);

// Console equivalent of the Tools menu entry (also usable from -ExecCmds).
static FAutoConsoleCommand GRetroRepairMaterialsCmd(
	TEXT("RetroLighting.RepairMasterMaterials"),
	TEXT("Regenerate RetroLighting material functions and master materials from code."),
	FConsoleCommandDelegate::CreateStatic(&URetroMaterialFactory::CreateOrRepairMasterMaterials));

void FRetroLightingEditorModule::StartupModule()
{
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(
		this, &FRetroLightingEditorModule::RegisterMenus));

	// Mirror the active level viewport's Unlit view mode into the subsystem so
	// editor worlds go fullbright in Unlit (our lighting is Unlit-shaded, so
	// the stock view mode would otherwise show the same darkness). Checked
	// every frame (two pointer reads); on a change the viewport is invalidated
	// so non-realtime viewports redraw with the new ambient immediately.
	ViewModeTickerHandle = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateLambda([](float)
		{
			const bool bUnlit =
				CVarRetroFullbrightInUnlit.GetValueOnGameThread() != 0 &&
				GCurrentLevelEditingViewportClient &&
				GCurrentLevelEditingViewportClient->GetViewMode() == VMI_Unlit;
			if (URetroLightingSubsystem::bEditorViewportUnlit != bUnlit)
			{
				URetroLightingSubsystem::bEditorViewportUnlit = bUnlit;
				if (GCurrentLevelEditingViewportClient)
				{
					GCurrentLevelEditingViewportClient->Invalidate();
				}
			}
			return true;
		}),
		0.f);
}

void FRetroLightingEditorModule::ShutdownModule()
{
	FTSTicker::GetCoreTicker().RemoveTicker(ViewModeTickerHandle);
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);
}

void FRetroLightingEditorModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->AddSection("RetroLighting", LOCTEXT("RetroLightingSection", "Retro Lighting"));

	Section.AddMenuEntry(
		"RetroFullbright",
		LOCTEXT("RetroFullbright", "Retro Fullbright"),
		LOCTEXT("RetroFullbrightTooltip", "Render all retro materials at full brightness (overrides GlobalAmbient with white) so dark areas are navigable while editing. Quake's r_fullbright."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Level.LightingScenarioIcon16x"),
		FUIAction(
			FExecuteAction::CreateLambda([]()
			{
				if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("RetroLighting.Fullbright")))
				{
					CVar->Set(CVar->GetInt() != 0 ? 0 : 1);
				}
			}),
			FCanExecuteAction(),
			FIsActionChecked::CreateLambda([]()
			{
				IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(TEXT("RetroLighting.Fullbright"));
				return CVar && CVar->GetInt() != 0;
			})),
		EUserInterfaceActionType::ToggleButton);

	Section.AddMenuEntry(
		"RetroRepairMaterials",
		LOCTEXT("RetroRepairMaterials", "Create/Repair Retro Material Assets"),
		LOCTEXT("RetroRepairMaterialsTooltip", "Regenerate RetroLighting material functions and master materials from code."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateStatic(&URetroMaterialFactory::CreateOrRepairMasterMaterials)));

	// Texture asset context menu: batch-create retro material instances.
	UToolMenu* TextureMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.Texture2D");
	FToolMenuSection& TextureSection = TextureMenu->FindOrAddSection("GetAssetActions");
	TextureSection.AddMenuEntry(
		"RetroCreateInstances",
		LOCTEXT("RetroCreateInstances", "Create Retro Material(s)"),
		LOCTEXT("RetroCreateInstancesTooltip", "Create one M_RetroWorld instance per selected texture (Albedo set), in a folder of your choosing."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MaterialInstanceConstant"),
		FUIAction(FExecuteAction::CreateStatic(&URetroMaterialFactory::CreateInstancesFromSelectedTextures)));

	// Material instance context menu: convert existing instances to retro.
	UToolMenu* MIMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu.MaterialInstanceConstant");
	FToolMenuSection& MISection = MIMenu->FindOrAddSection("GetAssetActions");
	MISection.AddMenuEntry(
		"RetroConvertInstances",
		LOCTEXT("RetroConvertInstances", "Convert to Retro Material(s)"),
		LOCTEXT("RetroConvertInstancesTooltip", "Reparent the selected material instances onto M_RetroWorld in place, carrying over a texture parameter of your choice (default BaseColorTexture) as the Albedo."),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.MaterialInstanceConstant"),
		FUIAction(FExecuteAction::CreateStatic(&URetroMaterialFactory::ConvertSelectedInstancesToRetro)));
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FRetroLightingEditorModule, RetroLightingEditor)
