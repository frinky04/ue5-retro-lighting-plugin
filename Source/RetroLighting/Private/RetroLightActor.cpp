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
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> CaptureOnlyTexture(
			TEXT("/Engine/EditorResources/S_SceneCaptureIcon"));
		if (SpriteTexture.Succeeded())
		{
			LightSprite = SpriteTexture.Get();
			SpriteComponent->Sprite = LightSprite;
		}
		if (CaptureOnlyTexture.Succeeded())
		{
			CaptureOnlySprite = CaptureOnlyTexture.Get();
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

	// Capture-only lights (Main View cleared) get the scene-capture icon so
	// "why can't I see this light" is answerable at a glance.
	if (SpriteComponent && LightComponent && LightSprite && CaptureOnlySprite)
	{
		const bool bCaptureOnly = (LightComponent->ViewChannels & RetroViewChannels::MainView) == 0;
		SpriteComponent->SetSprite(bCaptureOnly ? CaptureOnlySprite : LightSprite);
	}
}
#endif
