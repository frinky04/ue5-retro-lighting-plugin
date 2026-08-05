#include "RetroLightComponent.h"
#include "RetroLightingSubsystem.h"
#include "Components/AudioComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"

URetroLightComponent::URetroLightComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

float URetroLightComponent::EvaluateStyle(double StyleTimeSeconds) const
{
	if (LightStyle.IsEmpty())
	{
		return 1.f;
	}
	// One char per 0.1s, hard-stepped, looping.
	const int32 Frame = static_cast<int32>(StyleTimeSeconds * 10.0);
	const TCHAR C = FChar::ToLower(LightStyle[Frame % LightStyle.Len()]);
	if (C < TEXT('a') || C > TEXT('z'))
	{
		return 1.f;
	}
	// 'a' = 0, 'm' = 1.0, 'z' ~= 2.08.
	return static_cast<float>(C - TEXT('a')) / 12.f;
}

void URetroLightComponent::TickStyleOutput(double StyleTimeSeconds)
{
	const float Output = bEnabled ? EvaluateStyle(StyleTimeSeconds) : 0.f;

	UAudioComponent* Audio = CachedAudioComponent.Get();
	if (!Audio)
	{
		Audio = Cast<UAudioComponent>(AudioComponent.GetComponent(GetOwner()));
		CachedAudioComponent = Audio;
	}
	if (Audio)
	{
		Audio->SetVolumeMultiplier(Output * AudioVolumeScale);
	}

	// -1 sentinel: don't fire for the first sample after registration — nothing
	// "changed", the light just came into existence at that brightness.
	if (LastStyleOutput >= 0.f && Output != LastStyleOutput)
	{
		OnBrightnessChanged.Broadcast(Output, LastStyleOutput);
	}
	LastStyleOutput = Output;
}

FVector URetroLightComponent::GetAmbientWashLocation()
{
	if (!bSpotlight)
	{
		return GetComponentLocation();
	}

	const FVector Origin = GetComponentLocation();
	const FVector Dir = GetSpotDirection();
	if (CachedWashRadius == Radius && Origin.Equals(CachedWashOrigin) && Dir.Equals(CachedWashDir))
	{
		return CachedWashLocation;
	}
	CachedWashOrigin = Origin;
	CachedWashDir = Dir;
	CachedWashRadius = Radius;

	// The wash is fake first bounce: center it where the beam lands. Static
	// geometry only — the beam sweeping a passing character shouldn't yank the
	// room lighting around.
	FVector End = Origin + Dir * Radius;
	if (UWorld* World = GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(RetroSpotWash), /*bTraceComplex*/ false, GetOwner());
		if (World->LineTraceSingleByObjectType(Hit, Origin, End,
			FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			// Lift off the surface so the wash sphere isn't half-buried in it.
			End = Hit.ImpactPoint + Hit.ImpactNormal * 10.f;
		}
	}
	CachedWashLocation = End;
	return CachedWashLocation;
}

void URetroLightComponent::OnRegister()
{
	Super::OnRegister();
	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->RegisterLight(this);
		}
	}
}

void URetroLightComponent::OnUnregister()
{
	if (UWorld* World = GetWorld())
	{
		if (URetroLightingSubsystem* Subsystem = World->GetSubsystem<URetroLightingSubsystem>())
		{
			Subsystem->UnregisterLight(this);
		}
	}
	Super::OnUnregister();
}

#if WITH_EDITOR
void URetroLightComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	// The picker may now point at a different component; re-resolve next update.
	CachedAudioComponent = nullptr;
	Super::PostEditChangeProperty(PropertyChangedEvent);
}
#endif
