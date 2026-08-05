#pragma once

#include "CoreMinimal.h"

class UMaterialParameterCollection;

// Max dynamic light ENTRIES per world (ambient companions use two entries).
// KEEP IN SYNC: loop clamp in the factory-generated Custom node code
// (URetroMaterialFactory::BuildWorldFunction uses this define directly).
#define MAX_RETRO_LIGHTS 64

// float4 rows per light entry in the data channel.
#define RETRO_LIGHT_DATA_ROWS 4

/**
 * The RetroLighting data channel: how per-world light data reaches materials.
 *
 * Light data lives in a Material Parameter Collection asset
 * (/RetroLighting/MPC_RetroLightData) as a flat array of vector parameters.
 * The engine gives every UWorld its own instance of the collection, so each
 * world (game, PIE, editor, inventory-render worlds, ...) gets its own light
 * data with no per-material plumbing: any material instance rooted at the
 * generated master samples the right data the moment it exists.
 *
 * Vector parameter layout (order matters — see HACK SURFACE below):
 *   [0]                = Meta: rgb = effective global ambient, a = light count
 *                        (+0.5 = evaluate the loop per vertex — see
 *                        RetroLighting.VertexLighting and the factory nodes)
 *   [1 + i*4 + row]    = light entry i, rows 0..3:
 *     row 0 = xyz world position, w = radius
 *     row 1 = rgb Color*Intensity*StyleScale (negative = anti-light),
 *             a = signed falloff exponent (sign selects mode, see RetroFalloff)
 *     row 2 = x vertical falloff scale, w mode selector:
 *               0 = omni (y/z unused, uploaded as 1)
 *               1 = spotlight: y cos(inner cone), z cos(outer cone)
 *               2 = omni composite ambient: y wash intensity scale, z wash
 *                   radius scale
 *               3 = spot composite ambient: y/z cone cosines as mode 1; wash
 *                   parameters ride in row 3 (axis * wash distance, w packs
 *                   diffuse mode + quantized wash scales)
 *             (composite modes fold the ambient companion into one entry —
 *              see RetroAccumulateLight in RetroLightingCommon.ush)
 *     row 3 = xyz world-space cone axis (unit; mode 3: axis * wash distance),
 *             w diffuse mode (mode 3: packed — see RetroLightingCommon.ush)
 *             (RetroLighting.DiffuseMode: 0 none, 1 half lambert, 2 lambert —
 *             see RetroDiffuse in RetroLightingCommon.ush)
 *
 * ---------------------------------------------------------------------------
 * HACK SURFACE — maintained assumptions about engine internals (UE 5.7).
 * Re-verify each on engine upgrades; every claim lists its evidence file.
 *
 * 1. Generated material HLSL exposes a referenced parameter collection as a
 *    cbuffer named "MaterialCollection<N>" with a single member
 *    "float4 Vectors[]", and N is the order of first reference in the
 *    material (we index it directly from a Custom node).
 *      Engine\Source\Runtime\Engine\Private\Materials\HLSLMaterialTranslator.cpp
 *      ("MaterialCollection%u.Vectors[%u]") and MaterialIRToHLSLTranslator.cpp.
 *    => CONSTRAINT: MPC_RetroLightData must be the FIRST (ideally only)
 *       parameter collection referenced by any material that calls
 *       MF_RetroWorldLighting, so it compiles as MaterialCollection0.
 *
 * 2. Vectors[] packs all scalar parameters first (4 per float4), then vector
 *    parameters in declaration order. We keep the collection scalar-free and
 *    Base-less so vector parameter order == Vectors[] index.
 *      Engine\Source\Runtime\Engine\Private\Materials\ParameterCollection.cpp
 *      (GetTotalVectorStorage, GetParameterIndex).
 *    => CONSTRAINT: never add scalar parameters or a Base collection to
 *       MPC_RetroLightData, and never reorder its vector parameters.
 *       ValidateCollection() enforces the observable parts at runtime.
 *
 * 3. The collection uniform buffer declares Vectors with
 *    EShaderPrecisionModifier::Half (ParameterCollection.cpp,
 *    CreateBufferStruct). Full float32 on desktop; on mobile/mediump this
 *    would wreck world-space light positions. Desktop-only technique.
 *
 * 4. Per-world routing relies on UWorld::GetParameterCollectionInstance and
 *    UMaterialParameterCollectionInstance::SetVectorParameterValue batching
 *    value changes into one deferred uniform-buffer update per frame
 *    (ParameterCollection.cpp, UpdateRenderState/DeferredUpdateRenderState).
 *    Worlds without a URetroLightingSubsystem (asset previews, thumbnails)
 *    render with the collection defaults: white ambient, zero lights.
 *
 * 5. Per-view lighting (URetroSceneCapture2D) relies on a manual
 *    USceneCaptureComponent2D::CaptureScene() seeing same-frame collection
 *    writes: CaptureScene calls World->SendAllEndOfFrameUpdates() before it
 *    renders, and SendAllEndOfFrameUpdates calls
 *    FlushDeferredParameterCollectionInstanceUpdates(), which pushes every
 *    pending instance update to the render thread ahead of the capture's
 *    render commands. So "write capture data -> CaptureScene() -> write main
 *    data back" gives the capture (and only the capture) the swapped-in
 *    lights; the restore rides the ordinary end-of-frame flush.
 *      Engine\Source\Runtime\Engine\Private\Components\SceneCaptureComponent.cpp
 *      (USceneCaptureComponent2D::CaptureScene) and LevelTick.cpp
 *      (UWorld::SendAllEndOfFrameUpdates / FlushDeferredParameter-
 *      CollectionInstanceUpdates).
 *    => CONSTRAINT: per-view captures must use manual CaptureScene();
 *       the deferred paths (bCaptureEveryFrame, bCaptureOnMovement) render
 *       outside the swap and see main-view data. URetroSceneCapture2D
 *       force-disables both.
 * ---------------------------------------------------------------------------
 */
namespace RetroLightingChannel
{
	/** Object path of the collection asset (created by the editor factory). */
	RETROLIGHTING_API const TCHAR* GetCollectionPath();

	/** Name of the Meta vector parameter (index 0). */
	RETROLIGHTING_API FName GetMetaParamName();

	/** Name of the row parameter for a light entry (index 1 + Entry*4 + Row). */
	RETROLIGHTING_API const FName& GetLightRowParamName(int32 Entry, int32 Row);

	/** Total vector parameters the collection must contain. */
	inline constexpr int32 NumVectorParameters()
	{
		return 1 + MAX_RETRO_LIGHTS * RETRO_LIGHT_DATA_ROWS;
	}

	/**
	 * Startup self-test for the hack surface: verifies the collection matches
	 * the layout the generated shader code indexes into (no scalars, expected
	 * vector names in expected order). Returns false with a reason on drift.
	 */
	RETROLIGHTING_API bool ValidateCollection(const UMaterialParameterCollection* Collection, FString& OutError);
}
