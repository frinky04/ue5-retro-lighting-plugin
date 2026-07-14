#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RetroLightActor.generated.h"

class URetroLightComponent;
class UBillboardComponent;
class UArrowComponent;
class UTexture2D;

/** Placeable retro light. Root = URetroLightComponent plus an editor-only sprite. */
UCLASS(ClassGroup = (RetroLighting), meta = (DisplayName = "Retro Light"))
class RETROLIGHTING_API ARetroLight : public AActor
{
	GENERATED_BODY()

public:
	ARetroLight();

#if WITH_EDITOR
	/** Show the aiming arrow only for spotlights; swap the sprite for capture-only lights. */
	virtual void OnConstruction(const FTransform& Transform) override;
#endif

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Retro Light")
	TObjectPtr<URetroLightComponent> LightComponent;

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;

	/** Editor-only cone-axis indicator, visible only for spotlights. */
	UPROPERTY()
	TObjectPtr<UArrowComponent> ArrowComponent;

	/** Sprite for lights every camera sees. */
	UPROPERTY()
	TObjectPtr<UTexture2D> LightSprite;

	/** Sprite for lights with Main View cleared (visible only to matching captures). */
	UPROPERTY()
	TObjectPtr<UTexture2D> CaptureOnlySprite;
#endif
};
