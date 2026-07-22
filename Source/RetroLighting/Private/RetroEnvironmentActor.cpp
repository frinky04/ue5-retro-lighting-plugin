#include "RetroEnvironmentActor.h"

#include "RetroLighting.h"
#include "RetroLightingSubsystem.h"

#include "Components/BillboardComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

ARetroEnvironment::ARetroEnvironment()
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

void ARetroEnvironment::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->RegisterEnvironment(this);
		}
	}
}

void ARetroEnvironment::PostUnregisterAllComponents()
{
	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->UnregisterEnvironment(this);
		}
	}
	Super::PostUnregisterAllComponents();
}

ERetroSkyMode ARetroEnvironment::GetEffectiveSkyMode(bool bLogMissingTexture)
{
	if (SkyMode == ERetroSkyMode::Cubemap &&
		(!SkyCubemap || !SkyCubemap->GetResource() || !SkyCubemap->TextureReference.TextureReferenceRHI.IsValid()))
	{
		if (bLogMissingTexture && !SkyCubemap && !bWarnedMissingCubemap)
		{
			bWarnedMissingCubemap = true;
			UE_LOG(LogRetroLighting, Warning,
				TEXT("%s: Cubemap sky has no texture; using the procedural sky until one is assigned."),
				*GetPathName());
		}
		return ERetroSkyMode::Procedural;
	}
	if (SkyMode == ERetroSkyMode::Equirectangular &&
		(!SkyPanorama || !SkyPanorama->GetResource() || !SkyPanorama->TextureReference.TextureReferenceRHI.IsValid()))
	{
		if (bLogMissingTexture && !SkyPanorama && !bWarnedMissingPanorama)
		{
			bWarnedMissingPanorama = true;
			UE_LOG(LogRetroLighting, Warning,
				TEXT("%s: Equirectangular sky has no texture; using the procedural sky until one is assigned."),
				*GetPathName());
		}
		return ERetroSkyMode::Procedural;
	}
	return SkyMode;
}
