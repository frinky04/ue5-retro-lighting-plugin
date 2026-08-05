#include "RetroMaterialFactory.h"

#include "RetroLighting.h"
#include "RetroLightingChannel.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "ContentBrowserModule.h"
#include "Dialogs/DlgPickPath.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IContentBrowserSingleton.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "MaterialDomain.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	const TCHAR* WorldMaterialName = TEXT("M_RetroWorld");
	const TCHAR* WorldFunctionName = TEXT("MF_RetroWorldLighting");

	void SaveAssetPackage(UObject* Asset)
	{
		UPackage* Package = Asset->GetPackage();
		Package->MarkPackageDirty();
		const FString FileName = FPackageName::LongPackageNameToFilename(
			Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		if (!UPackage::SavePackage(Package, Asset, *FileName, SaveArgs))
		{
			UE_LOG(LogRetroLighting, Warning, TEXT("Failed to save %s"), *Package->GetName());
		}
	}

	UMaterialExpressionTextureSampleParameter2D* MakeTextureSampleParam(
		UMaterial* Mat, const TCHAR* Name, UTexture2D* Default, EMaterialSamplerType SamplerType, int32 X, int32 Y)
	{
		UMaterialExpressionTextureSampleParameter2D* Param = NewObject<UMaterialExpressionTextureSampleParameter2D>(Mat);
		Param->ParameterName = Name;
		Param->Texture = Default;
		Param->SamplerType = SamplerType;
		Param->MaterialExpressionEditorX = X;
		Param->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Param);
		return Param;
	}

	UMaterialExpressionTextureCoordinate* MakeTexCoord(UMaterial* Mat, int32 Index, int32 X, int32 Y)
	{
		UMaterialExpressionTextureCoordinate* TexCoord = NewObject<UMaterialExpressionTextureCoordinate>(Mat);
		TexCoord->CoordinateIndex = Index;
		TexCoord->MaterialExpressionEditorX = X;
		TexCoord->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(TexCoord);
		return TexCoord;
	}

	UMaterialExpressionVertexNormalWS* MakeVertexNormal(UMaterial* Mat, int32 X, int32 Y)
	{
		UMaterialExpressionVertexNormalWS* Normal = NewObject<UMaterialExpressionVertexNormalWS>(Mat);
		Normal->MaterialExpressionEditorX = X;
		Normal->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Normal);
		return Normal;
	}

	UMaterialExpressionWorldPosition* MakeWorldPosition(UMaterial* Mat, int32 X, int32 Y)
	{
		UMaterialExpressionWorldPosition* WorldPosition = NewObject<UMaterialExpressionWorldPosition>(Mat);
		WorldPosition->WorldPositionShaderOffset = WPT_Default;
		WorldPosition->MaterialExpressionEditorX = X;
		WorldPosition->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(WorldPosition);
		return WorldPosition;
	}

	void AddCustomInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput Input;
		Input.InputName = Name;
		Input.Input.Connect(0, From);
		Custom->Inputs.Add(Input);
	}

	void CollectFunctionIds(
		UMaterialFunction* Function,
		TMap<FName, FGuid>& InputIds,
		TMap<FName, FGuid>& OutputIds)
	{
		for (UMaterialExpression* Expression : Function->GetExpressions())
		{
			if (UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
			{
				if (Input->InputName != NAME_None && Input->Id.IsValid())
				{
					InputIds.Add(Input->InputName, Input->Id);
				}
			}
			else if (UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
			{
				if (Output->OutputName != NAME_None && Output->Id.IsValid())
				{
					OutputIds.Add(Output->OutputName, Output->Id);
				}
			}
		}
	}

	UMaterialExpressionFunctionInput* MakeFunctionInput(
		UMaterialFunction* Function,
		const TMap<FName, FGuid>& ExistingIds,
		const TCHAR* Name,
		EFunctionInputType Type,
		const FVector4f& Preview,
		int32 SortPriority,
		int32 X,
		int32 Y)
	{
		UMaterialExpressionFunctionInput* Input = NewObject<UMaterialExpressionFunctionInput>(Function);
		Input->InputName = Name;
		Input->InputType = Type;
		Input->PreviewValue = Preview;
		Input->bUsePreviewValueAsDefault = true;
		Input->SortPriority = SortPriority;
		Input->MaterialExpressionEditorX = X;
		Input->MaterialExpressionEditorY = Y;
		if (const FGuid* ExistingId = ExistingIds.Find(Input->InputName))
		{
			Input->Id = *ExistingId;
		}
		else
		{
			Input->ConditionallyGenerateId(true);
		}
		Function->GetExpressionCollection().AddExpression(Input);
		return Input;
	}

	UMaterialExpressionFunctionOutput* MakeFunctionOutput(
		UMaterialFunction* Function,
		const TMap<FName, FGuid>& ExistingIds,
		const TCHAR* Name,
		int32 SortPriority,
		UMaterialExpression* From,
		int32 X,
		int32 Y)
	{
		UMaterialExpressionFunctionOutput* Output = NewObject<UMaterialExpressionFunctionOutput>(Function);
		Output->OutputName = Name;
		Output->SortPriority = SortPriority;
		Output->A.Connect(0, From);
		Output->MaterialExpressionEditorX = X;
		Output->MaterialExpressionEditorY = Y;
		if (const FGuid* ExistingId = ExistingIds.Find(Output->OutputName))
		{
			Output->Id = *ExistingId;
		}
		else
		{
			Output->ConditionallyGenerateId(true);
		}
		Function->GetExpressionCollection().AddExpression(Output);
		return Output;
	}

	UMaterialExpressionMaterialFunctionCall* MakeFunctionCall(
		UMaterial* Mat, UMaterialFunction* Function, int32 X, int32 Y)
	{
		UMaterialExpressionMaterialFunctionCall* Call = NewObject<UMaterialExpressionMaterialFunctionCall>(Mat);
		Call->SetMaterialFunction(Function);
		Call->UpdateFromFunctionResource();
		Call->MaterialExpressionEditorX = X;
		Call->MaterialExpressionEditorY = Y;
		Mat->GetExpressionCollection().AddExpression(Call);
		return Call;
	}

	void ConnectFunctionInput(
		UMaterialExpressionMaterialFunctionCall* Call,
		const TCHAR* Name,
		UMaterialExpression* From,
		int32 OutputIndex = 0)
	{
		const FName InputName(Name);
		for (int32 Index = 0; Index < Call->FunctionInputs.Num(); ++Index)
		{
			UMaterialExpressionFunctionInput* FunctionInput = Call->FunctionInputs[Index].ExpressionInput;
			if ((FunctionInput && FunctionInput->InputName == InputName) ||
				(!FunctionInput && Call->GetInputName(Index) == InputName))
			{
				Call->FunctionInputs[Index].Input.Connect(OutputIndex, From);
				return;
			}
		}
	}

	void ResetMaterialForBuild(UMaterial* Mat)
	{
		Mat->PreEditChange(nullptr);
		Mat->GetExpressionCollection().Empty();
		Mat->GetEditorOnlyData()->EmissiveColor = FColorMaterialInput();
		Mat->GetEditorOnlyData()->OpacityMask = FScalarMaterialInput();
		Mat->MaterialDomain = MD_Surface;
		Mat->BlendMode = BLEND_Opaque;
		Mat->SetShadingModel(MSM_Unlit);
	}

	void ResetFunctionForBuild(UMaterialFunction* Function)
	{
		Function->PreEditChange(nullptr);
		Function->GetExpressionCollection().Empty();
		Function->bExposeToLibrary = true;
		Function->LibraryCategoriesText.Reset();
		Function->LibraryCategoriesText.Add(NSLOCTEXT("RetroLighting", "FunctionLibraryCategory", "Retro Lighting"));
		Function->PreviewMaterialDomain = MD_Surface;
		Function->PreviewBlendMode = BLEND_Opaque;
	}

	void FinalizeMaterial(UMaterial* Mat, bool bCreated)
	{
		{
			FMaterialUpdateContext UpdateContext;
			UpdateContext.AddMaterial(Mat);
			Mat->PostEditChange();
		}
		Mat->MarkPackageDirty();
		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(Mat);
		}
		SaveAssetPackage(Mat);
	}

	void FinalizeFunction(UMaterialFunction* Function, bool bCreated)
	{
		{
			FMaterialUpdateContext UpdateContext;
			Function->ForceRecompileForRendering(UpdateContext, nullptr);
			Function->PostEditChange();
		}
		Function->MarkPackageDirty();
		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(Function);
		}
		SaveAssetPackage(Function);
	}
}

UTexture2D* URetroMaterialFactory::GetOrCreateBlackTexture()
{
	if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, TEXT("/RetroLighting/T_RetroBlack.T_RetroBlack")))
	{
		return Existing;
	}

	UPackage* Package = CreatePackage(TEXT("/RetroLighting/T_RetroBlack"));
	UTexture2D* Tex = NewObject<UTexture2D>(Package, TEXT("T_RetroBlack"), RF_Public | RF_Standalone);
	const uint8 BlackPixel[4] = { 0, 0, 0, 255 }; // BGRA
	Tex->Source.Init(1, 1, 1, 1, TSF_BGRA8, BlackPixel);
	Tex->SRGB = false;
	Tex->CompressionSettings = TC_Default;
	Tex->MipGenSettings = TMGS_NoMipmaps;
	Tex->PostEditChange();
	FAssetRegistryModule::AssetCreated(Tex);
	SaveAssetPackage(Tex);
	return Tex;
}

UMaterial* URetroMaterialFactory::GetOrCreateMaterialAsset(const TCHAR* AssetName, bool& bOutCreated)
{
	bOutCreated = false;
	const FString PackageName = FString::Printf(TEXT("/RetroLighting/%s"), AssetName);
	const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackageName, AssetName);
	if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, *ObjectPath))
	{
		return Existing;
	}
	UPackage* Package = CreatePackage(*PackageName);
	bOutCreated = true;
	return NewObject<UMaterial>(Package, FName(AssetName), RF_Public | RF_Standalone);
}

UMaterialFunction* URetroMaterialFactory::GetOrCreateMaterialFunctionAsset(const TCHAR* AssetName, bool& bOutCreated)
{
	bOutCreated = false;
	const FString PackageName = FString::Printf(TEXT("/RetroLighting/%s"), AssetName);
	const FString ObjectPath = FString::Printf(TEXT("%s.%s"), *PackageName, AssetName);
	if (UMaterialFunction* Existing = LoadObject<UMaterialFunction>(nullptr, *ObjectPath))
	{
		return Existing;
	}
	UPackage* Package = CreatePackage(*PackageName);
	bOutCreated = true;
	return NewObject<UMaterialFunction>(Package, FName(AssetName), RF_Public | RF_Standalone);
}

UMaterialParameterCollection* URetroMaterialFactory::GetOrCreateLightDataCollection()
{
	UMaterialParameterCollection* Collection =
		LoadObject<UMaterialParameterCollection>(nullptr, RetroLightingChannel::GetCollectionPath());
	bool bCreated = false;
	if (!Collection)
	{
		UPackage* Package = CreatePackage(TEXT("/RetroLighting/MPC_RetroLightData"));
		Collection = NewObject<UMaterialParameterCollection>(
			Package, TEXT("MPC_RetroLightData"), RF_Public | RF_Standalone);
		bCreated = true;
	}

	FString LayoutError;
	const bool bLayoutValid = RetroLightingChannel::ValidateCollection(Collection, LayoutError);
	if (!bLayoutValid)
	{
		// Rebuild to the layout in RetroLightingChannel.h, preserving the Ids
		// of parameters that already exist so expression references survive.
		const auto MakeParam = [Collection](const FName& Name, const FLinearColor& Default)
		{
			FCollectionVectorParameter Param;
			Param.ParameterName = Name;
			Param.DefaultValue = Default;
			if (const FCollectionVectorParameter* Existing = Collection->GetVectorParameterByName(Name))
			{
				Param.Id = Existing->Id;
			}
			return Param;
		};

		TArray<FCollectionVectorParameter> NewParams;
		NewParams.Reserve(RetroLightingChannel::NumVectorParameters());
		// Meta default doubles as the "no subsystem writing" look for preview
		// worlds (thumbnails, material editor): white ambient, zero lights.
		NewParams.Add(MakeParam(RetroLightingChannel::GetMetaParamName(), FLinearColor(1.f, 1.f, 1.f, 0.f)));
		for (int32 Entry = 0; Entry < MAX_RETRO_LIGHTS; ++Entry)
		{
			for (int32 Row = 0; Row < RETRO_LIGHT_DATA_ROWS; ++Row)
			{
				NewParams.Add(MakeParam(
					RetroLightingChannel::GetLightRowParamName(Entry, Row), FLinearColor(0.f, 0.f, 0.f, 0.f)));
			}
		}

		// PreEditChange snapshots the storage size so PostEditChange detects
		// the layout change, rebuilds the uniform buffer struct, regenerates
		// StateId, and recompiles referencing materials.
		Collection->PreEditChange(nullptr);
		Collection->ScalarParameters.Empty();
		Collection->VectorParameters = MoveTemp(NewParams);
		Collection->PostEditChange();

		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(Collection);
		}
		SaveAssetPackage(Collection);
		UE_LOG(LogRetroLighting, Log, TEXT("MPC_RetroLightData %s (%s)."),
			bCreated ? TEXT("created") : TEXT("repaired"),
			bCreated ? TEXT("new asset") : *LayoutError);
	}
	return Collection;
}

void URetroMaterialFactory::BuildWorldFunction(UMaterialFunction* Function)
{
	TMap<FName, FGuid> InputIds;
	TMap<FName, FGuid> OutputIds;
	CollectFunctionIds(Function, InputIds, OutputIds);
	ResetFunctionForBuild(Function);
	Function->Description = TEXT("Applies RetroLighting world-geometry lighting to a caller-provided base color.");
	Function->UserExposedCaption = TEXT("Retro World Lighting");

	UMaterialParameterCollection* Collection = GetOrCreateLightDataCollection();

	UMaterialExpressionFunctionInput* BaseColor = MakeFunctionInput(
		Function, InputIds, TEXT("BaseColor"), FunctionInput_Vector3,
		FVector4f(1.f, 1.f, 1.f, 0.f), 0, -950, -220);
	UMaterialExpressionFunctionInput* WorldPosition = MakeFunctionInput(
		Function, InputIds, TEXT("WorldPosition"), FunctionInput_Vector3,
		FVector4f(0.f, 0.f, 0.f, 0.f), 1, -950, -60);
	// Only used when a diffuse mode is active (RetroLighting.DiffuseMode);
	// callers that leave it unconnected get the straight-up default and, with
	// the mode off, the position-only look is unchanged either way.
	UMaterialExpressionFunctionInput* WorldNormal = MakeFunctionInput(
		Function, InputIds, TEXT("WorldNormal"), FunctionInput_Vector3,
		FVector4f(0.f, 0.f, 1.f, 0.f), 2, -950, 20);

	// Referencing the collection through a normal node makes the material bind
	// its uniform buffer (as MaterialCollection0) and hands the Custom node
	// the Meta vector; the light rows are then indexed directly in HLSL.
	UMaterialExpressionCollectionParameter* Meta = NewObject<UMaterialExpressionCollectionParameter>(Function);
	Meta->Collection = Collection;
	Meta->ParameterName = RetroLightingChannel::GetMetaParamName();
	Meta->ParameterId = Collection->GetParameterId(Meta->ParameterName);
	Meta->MaterialExpressionEditorX = -950;
	Meta->MaterialExpressionEditorY = 180;
	Function->GetExpressionCollection().AddExpression(Meta);

	// HACK SURFACE: indexes the collection's generated cbuffer directly —
	// MPC_RetroLightData must be the first collection the material references
	// so it compiles as MaterialCollection0. Layout + engine assumptions are
	// documented in RetroLightingChannel.h.
	//
	// The loop exists twice: a pixel node and a vertex node (behind a Vertex
	// Interpolator), gated so exactly one runs per frame and the other returns
	// zero — RetroLighting.VertexLighting flips between them at runtime via
	// the 0.5 flag in Meta.a, with no material recompile. The gated-off stage
	// skips its loop behind a uniform branch, so only one loop is ever paid.
	const auto MakeLoopCode = [](bool bVertexPass)
	{
		return FString::Printf(TEXT(
			"// GENERATED by URetroMaterialFactory (Tools > Retro Lighting > Create/Repair).\n"
			"// Reads this world's MPC_RetroLightData instance straight out of its uniform\n"
			"// buffer; see RetroLightingChannel.h for the layout and engine assumptions.\n"
			"// Meta.a = entry count, +0.5 when RetroLighting.VertexLighting is on. This\n"
			"// is the %s-stage node: it returns 0 when the other stage is active.\n"
			"if (frac(Meta.a) %s 0.25) { return float3(0.0, 0.0, 0.0); }\n"
			"float3 Add = 0.0;\n"
			"float3 DarkMul = 1.0;\n"
			"int Count = min((int)floor(Meta.a + 0.25), %d);\n"
			"for (int Idx = 0; Idx < Count; Idx++)\n"
			"{\n"
			"    int Base = 1 + Idx * %d;\n"
			"    RetroAccumulateLight(\n"
			"        MaterialCollection0.Vectors[Base + 0],\n"
			"        MaterialCollection0.Vectors[Base + 1],\n"
			"        MaterialCollection0.Vectors[Base + 2],\n"
			"        MaterialCollection0.Vectors[Base + 3],\n"
			"        WorldPosition, WorldNormal, Add, DarkMul);\n"
			"}\n"
			"return max((Meta.rgb + Add) * DarkMul, 0.0);\n"),
			bVertexPass ? TEXT("vertex") : TEXT("pixel"),
			bVertexPass ? TEXT("<") : TEXT(">"),
			MAX_RETRO_LIGHTS, RETRO_LIGHT_DATA_ROWS);
	};

	const auto MakeLoopNode = [Function, WorldPosition, WorldNormal, Meta, &MakeLoopCode](
		bool bVertexPass, int32 X, int32 Y)
	{
		UMaterialExpressionCustom* Node = NewObject<UMaterialExpressionCustom>(Function);
		Node->Description = bVertexPass
			? TEXT("RetroWorldLightingPerVertex")
			: TEXT("RetroWorldLightingPerPixel");
		Node->OutputType = CMOT_Float3;
		Node->IncludeFilePaths.Add(TEXT("/Plugin/RetroLighting/RetroLightingCommon.ush"));
		Node->Code = MakeLoopCode(bVertexPass);
		Node->Inputs.Empty();
		AddCustomInput(Node, TEXT("WorldPosition"), WorldPosition);
		AddCustomInput(Node, TEXT("WorldNormal"), WorldNormal);
		AddCustomInput(Node, TEXT("Meta"), Meta);
		Node->MaterialExpressionEditorX = X;
		Node->MaterialExpressionEditorY = Y;
		Function->GetExpressionCollection().AddExpression(Node);
		return Node;
	};

	UMaterialExpressionCustom* PixelLit = MakeLoopNode(false, -620, 20);
	UMaterialExpressionCustom* VertexLit = MakeLoopNode(true, -620, 220);

	UMaterialExpressionVertexInterpolator* Interpolator = NewObject<UMaterialExpressionVertexInterpolator>(Function);
	Interpolator->Input.Connect(0, VertexLit);
	Interpolator->MaterialExpressionEditorX = -440;
	Interpolator->MaterialExpressionEditorY = 220;
	Function->GetExpressionCollection().AddExpression(Interpolator);

	// One term is always zero, so the sum IS the active stage's light term.
	UMaterialExpressionAdd* CombinedLight = NewObject<UMaterialExpressionAdd>(Function);
	CombinedLight->A.Connect(0, PixelLit);
	CombinedLight->B.Connect(0, Interpolator);
	CombinedLight->MaterialExpressionEditorX = -300;
	CombinedLight->MaterialExpressionEditorY = 80;
	Function->GetExpressionCollection().AddExpression(CombinedLight);

	UMaterialExpressionMultiply* LitColor = NewObject<UMaterialExpressionMultiply>(Function);
	LitColor->A.Connect(0, BaseColor);
	LitColor->B.Connect(0, CombinedLight);
	LitColor->MaterialExpressionEditorX = -220;
	LitColor->MaterialExpressionEditorY = 80;
	Function->GetExpressionCollection().AddExpression(LitColor);

	MakeFunctionOutput(Function, OutputIds, TEXT("LitColor"), 0, LitColor, -120, 80);
}

void URetroMaterialFactory::BuildWorldMaterial(UMaterial* Mat)
{
	ResetMaterialForBuild(Mat);

	UTexture2D* Black = GetOrCreateBlackTexture();
	UTexture2D* White = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	UMaterialFunction* WorldFunction = GetOrCreateWorldFunction();

	UMaterialExpressionTextureSampleParameter2D* Albedo = MakeTextureSampleParam(
		Mat, TEXT("Albedo"), White ? White : Black, SAMPLERTYPE_Color, -900, -250);
	UMaterialExpression* UV0 = MakeTexCoord(Mat, 0, -1150, -220);
	Albedo->Coordinates.Connect(0, UV0);

	UMaterialExpressionWorldPosition* WorldPosition = MakeWorldPosition(Mat, -900, -40);
	// Vertex (not pixel) normal: unlit materials never evaluate the Normal
	// input, so a tangent-space normal map would not reach the shading here.
	UMaterialExpressionVertexNormalWS* VertexNormal = MakeVertexNormal(Mat, -900, 80);
	UMaterialExpressionMaterialFunctionCall* FunctionCall = MakeFunctionCall(Mat, WorldFunction, -520, -120);
	ConnectFunctionInput(FunctionCall, TEXT("BaseColor"), Albedo, 0);
	ConnectFunctionInput(FunctionCall, TEXT("WorldPosition"), WorldPosition);
	ConnectFunctionInput(FunctionCall, TEXT("WorldNormal"), VertexNormal);

	Mat->GetEditorOnlyData()->EmissiveColor.Connect(0, FunctionCall);
	// Albedo alpha remains available so instances can override Blend Mode to Masked.
	Mat->GetEditorOnlyData()->OpacityMask.Connect(4, Albedo);
}

UMaterial* URetroMaterialFactory::GetOrCreateWorldMaterial()
{
	bool bCreated = false;
	UMaterial* Mat = GetOrCreateMaterialAsset(WorldMaterialName, bCreated);
	if (bCreated)
	{
		BuildWorldMaterial(Mat);
		FinalizeMaterial(Mat, true);
	}
	return Mat;
}

UMaterialFunction* URetroMaterialFactory::GetOrCreateWorldFunction()
{
	bool bCreated = false;
	UMaterialFunction* Function = GetOrCreateMaterialFunctionAsset(WorldFunctionName, bCreated);
	if (bCreated)
	{
		BuildWorldFunction(Function);
		FinalizeFunction(Function, true);
	}
	return Function;
}

void URetroMaterialFactory::CreateInstancesFromSelectedTextures()
{
	FContentBrowserModule& ContentBrowser =
		FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	TArray<FAssetData> SelectedAssets;
	ContentBrowser.Get().GetSelectedAssets(SelectedAssets);

	TArray<UTexture*> Textures;
	for (const FAssetData& Asset : SelectedAssets)
	{
		if (UTexture* Texture = Cast<UTexture>(Asset.GetAsset()))
		{
			Textures.Add(Texture);
		}
	}
	if (Textures.Num() == 0)
	{
		FNotificationInfo Info(NSLOCTEXT("RetroLighting", "NoTexturesSelected",
			"Select one or more textures in the Content Browser first."));
		Info.ExpireDuration = 4.f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}

	TSharedRef<SDlgPickPath> PickPath = SNew(SDlgPickPath)
		.Title(NSLOCTEXT("RetroLighting", "PickMaterialFolder", "Choose a folder for the retro material instances"))
		.DefaultPath(FText::FromString(TEXT("/Game")));
	if (PickPath->ShowModal() != EAppReturnType::Ok)
	{
		return;
	}
	const FString Folder = PickPath->GetPath().ToString();

	UMaterial* Parent = GetOrCreateWorldMaterial();
	if (!Parent)
	{
		return;
	}

	int32 NumCreated = 0;
	for (UTexture* Texture : Textures)
	{
		FString BaseName = Texture->GetName();
		BaseName.RemoveFromStart(TEXT("T_"));
		const FString AssetName = TEXT("MI_") + BaseName;
		const FString PackageName = Folder / AssetName;

		UMaterialInstanceConstant* MIC = LoadObject<UMaterialInstanceConstant>(
			nullptr, *(PackageName + TEXT(".") + AssetName));
		const bool bCreated = (MIC == nullptr);
		UPackage* Package = MIC ? MIC->GetPackage() : CreatePackage(*PackageName);
		if (!MIC)
		{
			UMaterialInstanceConstantFactoryNew* MICFactory = NewObject<UMaterialInstanceConstantFactoryNew>();
			MICFactory->InitialParent = Parent;
			MIC = Cast<UMaterialInstanceConstant>(MICFactory->FactoryCreateNew(
				UMaterialInstanceConstant::StaticClass(), Package, FName(*AssetName),
				RF_Public | RF_Standalone, nullptr, GWarn));
		}
		if (!MIC)
		{
			UE_LOG(LogRetroLighting, Warning, TEXT("Failed to create %s"), *PackageName);
			continue;
		}
		MIC->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Albedo")), Texture);
		MIC->PostEditChange();
		if (bCreated)
		{
			FAssetRegistryModule::AssetCreated(MIC);
		}
		SaveAssetPackage(MIC);
		++NumCreated;
	}

	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("RetroLighting", "CreatedInstances", "Created {0} retro material instance(s) in {1}"),
		FText::AsNumber(NumCreated), FText::FromString(Folder)));
	Info.ExpireDuration = 5.f;
	FSlateNotificationManager::Get().AddNotification(Info);
	UE_LOG(LogRetroLighting, Log, TEXT("Created %d retro material instance(s) in %s"), NumCreated, *Folder);
}

namespace
{
	/** Tiny modal text prompt; returns false on cancel. */
	bool PromptForString(const FText& Title, const FText& Label, FString& InOutValue)
	{
		bool bConfirmed = false;
		TSharedPtr<SEditableTextBox> TextBox;
		TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(Title)
			.SizingRule(ESizingRule::Autosized)
			.SupportsMaximize(false)
			.SupportsMinimize(false);

		Window->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(12, 12, 12, 4)
			[
				SNew(STextBlock).Text(Label)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(12, 4)
			[
				SAssignNew(TextBox, SEditableTextBox)
				.Text(FText::FromString(InOutValue))
				.MinDesiredWidth(320.f)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(12, 8, 12, 12).HAlign(HAlign_Right)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton)
					.Text(NSLOCTEXT("RetroLighting", "PromptOK", "OK"))
					.OnClicked_Lambda([&bConfirmed, &Window]()
					{
						bConfirmed = true;
						Window->RequestDestroyWindow();
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton)
					.Text(NSLOCTEXT("RetroLighting", "PromptCancel", "Cancel"))
					.OnClicked_Lambda([&Window]()
					{
						Window->RequestDestroyWindow();
						return FReply::Handled();
					})
				]
			]);

		FSlateApplication::Get().AddModalWindow(Window, nullptr);
		if (bConfirmed && TextBox.IsValid())
		{
			InOutValue = TextBox->GetText().ToString().TrimStartAndEnd();
		}
		return bConfirmed && !InOutValue.IsEmpty();
	}
}

void URetroMaterialFactory::ConvertSelectedInstancesToRetro()
{
	FContentBrowserModule& ContentBrowser =
		FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
	TArray<FAssetData> SelectedAssets;
	ContentBrowser.Get().GetSelectedAssets(SelectedAssets);

	UMaterial* WorldMaster = GetOrCreateWorldMaterial();
	TArray<UMaterialInstanceConstant*> Instances;
	for (const FAssetData& Asset : SelectedAssets)
	{
		UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Asset.GetAsset());
		if (Instance && Instance->GetMaterial() != WorldMaster) // skip already-retro
		{
			Instances.Add(Instance);
		}
	}
	if (Instances.Num() == 0)
	{
		FNotificationInfo Info(NSLOCTEXT("RetroLighting", "NoInstancesSelected",
			"Select one or more (non-retro) material instances in the Content Browser first."));
		Info.ExpireDuration = 4.f;
		FSlateNotificationManager::Get().AddNotification(Info);
		return;
	}

	FString ParamName = TEXT("BaseColorTexture");
	if (!PromptForString(
		NSLOCTEXT("RetroLighting", "AlbedoParamTitle", "Convert to Retro Materials (in place)"),
		NSLOCTEXT("RetroLighting", "AlbedoParamLabel", "Texture parameter to carry over as the retro Albedo:"),
		ParamName))
	{
		return;
	}

	int32 NumConverted = 0;
	int32 NumSkipped = 0;
	for (UMaterialInstanceConstant* Instance : Instances)
	{
		// Read via the old parent chain before it goes away.
		UTexture* AlbedoTexture = nullptr;
		if (!Instance->GetTextureParameterValue(FMaterialParameterInfo(FName(*ParamName)), AlbedoTexture) || !AlbedoTexture)
		{
			UE_LOG(LogRetroLighting, Warning,
				TEXT("Convert: %s has no texture parameter '%s' — skipped."), *Instance->GetName(), *ParamName);
			++NumSkipped;
			continue;
		}

		// In-place: reparent this instance onto the retro master. Stale
		// parameter overrides from the old parent are cleared; base property
		// overrides (blend mode, two-sided, ...) are kept.
		Instance->Modify();
		Instance->ClearParameterValuesEditorOnly();
		Instance->SetParentEditorOnly(WorldMaster);
		Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Albedo")), AlbedoTexture);
		Instance->PostEditChange();
		SaveAssetPackage(Instance);
		++NumConverted;
	}

	FNotificationInfo Info(FText::Format(
		NSLOCTEXT("RetroLighting", "ConvertedInstances", "Converted {0} material instance(s) to retro in place{1}"),
		FText::AsNumber(NumConverted),
		NumSkipped > 0
			? FText::Format(NSLOCTEXT("RetroLighting", "ConvertSkipped", " ({0} skipped — see log)"), FText::AsNumber(NumSkipped))
			: FText::GetEmpty()));
	Info.ExpireDuration = 5.f;
	FSlateNotificationManager::Get().AddNotification(Info);
	UE_LOG(LogRetroLighting, Log, TEXT("Converted %d instance(s) to retro in place (%d skipped)."), NumConverted, NumSkipped);
}

void URetroMaterialFactory::CreateOrRepairMasterMaterials()
{
	bool bCreatedWorldFunction = false;
	UMaterialFunction* WorldFunction = GetOrCreateMaterialFunctionAsset(WorldFunctionName, bCreatedWorldFunction);
	BuildWorldFunction(WorldFunction);
	FinalizeFunction(WorldFunction, bCreatedWorldFunction);

	bool bCreatedWorld = false;
	UMaterial* WorldMat = GetOrCreateMaterialAsset(WorldMaterialName, bCreatedWorld);
	BuildWorldMaterial(WorldMat);
	FinalizeMaterial(WorldMat, bCreatedWorld);

	UE_LOG(LogRetroLighting, Log, TEXT("Retro material assets %s."),
		(bCreatedWorldFunction || bCreatedWorld) ? TEXT("created") : TEXT("repaired"));
}
