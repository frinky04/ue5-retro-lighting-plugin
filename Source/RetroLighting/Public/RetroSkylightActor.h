#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RetroSkylightActor.generated.h"

class UBillboardComponent;

/** Placeable world ambient light for Retro Lighting. */
UCLASS(ClassGroup = (RetroLighting), meta = (DisplayName = "Retro Skylight"))
class RETROLIGHTING_API ARetroSkylight : public AActor
{
	GENERATED_BODY()

public:
	ARetroSkylight();

	virtual void PostRegisterAllComponents() override;
	virtual void PostUnregisterAllComponents() override;

	/** Ambient-light tint applied uniformly across the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Skylight")
	FLinearColor LightColor = FLinearColor::White;

	/** Scalar brightness applied to Light Color. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Skylight", meta = (ClampMin = "0.0"))
	float Intensity = 0.03f;

	/** Whether this skylight currently overrides the project ambient setting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Skylight")
	bool bEnabled = true;

	FLinearColor GetAmbientLight() const { return LightColor * Intensity; }

#if WITH_EDITORONLY_DATA
private:
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
#endif
};
