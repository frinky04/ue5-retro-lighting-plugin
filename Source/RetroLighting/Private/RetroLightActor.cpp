#include "RetroLightActor.h"
#include "RetroLightComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BillboardComponent.h"
#include "UObject/ConstructorHelpers.h"

ARetroLight::ARetroLight()
{
	PrimaryActorTick.bCanEverTick = false;

	LightComponent = CreateDefaultSubobject<URetroLightComponent>(TEXT("LightComponent"));
	RootComponent = LightComponent;

#if WITH_EDITORONLY_DATA
	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(
			TEXT("/Engine/EditorResources/LightIcons/S_LightPoint"));
		if (SpriteTexture.Succeeded())
		{
			SpriteComponent->Sprite = SpriteTexture.Get();
		}
		SpriteComponent->SetupAttachment(RootComponent);
		SpriteComponent->SetUsingAbsoluteScale(true);
		SpriteComponent->bIsScreenSizeScaled = true;
	}

	ArrowComponent = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	if (ArrowComponent)
	{
		ArrowComponent->ArrowColor = FColor(255, 235, 160);
		ArrowComponent->bTreatAsASprite = true;
		ArrowComponent->SetupAttachment(RootComponent);
		ArrowComponent->bIsScreenSizeScaled = true;
		ArrowComponent->SetVisibility(false);
	}
#endif
}

#if WITH_EDITOR
void ARetroLight::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (ArrowComponent && LightComponent)
	{
		ArrowComponent->SetVisibility(LightComponent->bSpotlight);
	}
}
#endif
