#include "RetroSkylightActor.h"

#include "RetroLightingSubsystem.h"
#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "UObject/ConstructorHelpers.h"

ARetroSkylight::ARetroSkylight()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

#if WITH_EDITORONLY_DATA
	SpriteComponent = CreateEditorOnlyDefaultSubobject<UBillboardComponent>(TEXT("Sprite"));
	if (SpriteComponent)
	{
		static ConstructorHelpers::FObjectFinderOptional<UTexture2D> SpriteTexture(
			TEXT("/Engine/EditorResources/LightIcons/S_LightDirectional"));
		if (SpriteTexture.Succeeded())
		{
			SpriteComponent->Sprite = SpriteTexture.Get();
		}
		SpriteComponent->SetupAttachment(RootComponent);
		SpriteComponent->SetUsingAbsoluteScale(true);
		SpriteComponent->bIsScreenSizeScaled = true;
	}
#endif
}

void ARetroSkylight::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->RegisterSkylight(this);
		}
	}
}

void ARetroSkylight::PostUnregisterAllComponents()
{
	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->UnregisterSkylight(this);
		}
	}

	Super::PostUnregisterAllComponents();
}
