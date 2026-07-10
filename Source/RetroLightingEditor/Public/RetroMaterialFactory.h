#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RetroMaterialFactory.generated.h"

class UMaterial;
class UMaterialFunction;
class UMaterialParameterCollection;
class UTexture2D;

/**
 * Builds the plugin's material functions and template master materials
 * programmatically so they are always reproducible from code.
 */
UCLASS()
class RETROLIGHTINGEDITOR_API URetroMaterialFactory : public UObject
{
	GENERATED_BODY()

public:
	/** Create or rebuild the generated material functions and master materials. */
	static void CreateOrRepairMasterMaterials();

	/** Load M_RetroWorld, building it if missing. */
	static UMaterial* GetOrCreateWorldMaterial();

	/**
	 * Batch utility: create one M_RetroWorld instance per texture selected in
	 * the Content Browser (Albedo set), in a folder picked by the user.
	 */
	static void CreateInstancesFromSelectedTextures();

	/**
	 * Batch utility: convert the material instances selected in the Content
	 * Browser to retro IN PLACE — each instance is reparented onto
	 * M_RetroWorld, carrying over one texture parameter (name prompted,
	 * default "BaseColorTexture") as the retro Albedo. Everything referencing
	 * the instance becomes retro automatically.
	 */
	static void ConvertSelectedInstancesToRetro();

private:
	static UMaterial* GetOrCreateMaterialAsset(const TCHAR* AssetName, bool& bOutCreated);
	static UMaterialFunction* GetOrCreateMaterialFunctionAsset(const TCHAR* AssetName, bool& bOutCreated);
	static UTexture2D* GetOrCreateBlackTexture();
	/** Load MPC_RetroLightData, creating or repairing it to match the layout
	    in RetroLightingChannel.h (existing parameter Ids are preserved). */
	static UMaterialParameterCollection* GetOrCreateLightDataCollection();
	static UMaterialFunction* GetOrCreateWorldFunction();
	static void BuildWorldFunction(UMaterialFunction* Function);
	static void BuildWorldMaterial(UMaterial* Material);
};
