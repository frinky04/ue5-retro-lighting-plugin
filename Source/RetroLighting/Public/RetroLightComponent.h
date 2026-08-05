#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Engine/EngineTypes.h"
#include "RetroViewChannel.h"
#include "RetroLightComponent.generated.h"

class UAudioComponent;

/** See URetroLightComponent::OnBrightnessChanged. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FRetroLightBrightnessChanged,
	float, NewBrightness, float, OldBrightness);

UENUM(BlueprintType)
enum class ERetroLightFalloff : uint8
{
	/** pow(saturate(1 - d/r), E) — classic compact pool, zero at Radius. */
	Windowed,
	/**
	 * GL-fixed-function feel: 1/d^2 hot core near the light plus a dim tail
	 * that keeps filling the whole Radius while fading with distance
	 * (windowed to zero at Radius). Room-fill from a single light.
	 */
	InverseSquare
};

/**
 * The plugin's only light type. Full-wrap (no N·L) distance-falloff light,
 * fully dynamic. Registers with URetroLightingSubsystem; no tick.
 */
UCLASS(ClassGroup = (RetroLighting), meta = (BlueprintSpawnableComponent))
class RETROLIGHTING_API URetroLightComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	URetroLightComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light")
	FLinearColor Color = FLinearColor::White;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", meta = (ClampMin = "0.0"))
	float Intensity = 1.f;

	/** Falloff radius in world units. atten = saturate(1 - d/r)^FalloffExponent, no normal term. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", meta = (ClampMin = "0.0"))
	float Radius = 512.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light")
	ERetroLightFalloff FalloffMode = ERetroLightFalloff::Windowed;

	/**
	 * Scales the vertical (Z) component of the falloff distance. 1 = spherical.
	 * > 1 falls off faster vertically (a squashed disc — good for ceiling lamps
	 * that shouldn't climb walls); < 1 slower; 0 = no vertical falloff at all
	 * (a vertical cylinder of light). Applies to the ambient companion too.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", meta = (ClampMin = "0.0", ClampMax = "16.0"))
	float VerticalFalloff = 1.f;

	/**
	 * Core tightness. Windowed: curve exponent (2 = classic pool, < 1 = slow
	 * fade). InverseSquare: higher = smaller/hotter core relative to Radius
	 * (2 = half brightness at Radius/4).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", meta = (ClampMin = "0.1", ClampMax = "8.0"))
	float FalloffExponent = 2.f;

	/** Exponent with the falloff mode packed into its sign, as stored in the light texture. */
	float GetSignedFalloffExponent() const
	{
		return FalloffMode == ERetroLightFalloff::InverseSquare ? -FalloffExponent : FalloffExponent;
	}

	/**
	 * Cone (spotlight) mode. The light only affects surfaces inside a cone aimed
	 * down the component's forward (+X) axis — rotate the actor/component to aim.
	 * Distance falloff (Radius/FalloffMode/VerticalFalloff) still applies inside
	 * the cone; the cone just gates it by angle. Off = omnidirectional (default).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light|Spotlight")
	bool bSpotlight = false;

	/** Half-angle (degrees, from the axis) of the full-brightness inner cone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light|Spotlight",
		meta = (ClampMin = "0.0", ClampMax = "89.0", EditCondition = "bSpotlight"))
	float SpotInnerConeAngle = 25.f;

	/** Half-angle (degrees, from the axis) where the cone fades to zero. Clamped >= inner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light|Spotlight",
		meta = (ClampMin = "0.0", ClampMax = "89.0", EditCondition = "bSpotlight"))
	float SpotOuterConeAngle = 35.f;

	/** World-space cone axis (component forward). Unit length. */
	FVector GetSpotDirection() const { return GetForwardVector(); }

	/** cos of the (clamped) inner cone half-angle — full brightness at/above this. */
	float GetSpotCosInner() const
	{
		return FMath::Cos(FMath::DegreesToRadians(FMath::Min(SpotInnerConeAngle, SpotOuterConeAngle)));
	}

	/** cos of the outer cone half-angle — zero at/below this. */
	float GetSpotCosOuter() const
	{
		return FMath::Cos(FMath::DegreesToRadians(FMath::Max(SpotInnerConeAngle, SpotOuterConeAngle)));
	}

	/**
	 * Quake-style animation pattern, empty = steady. Chars 'a'..'z' map to
	 * brightness 0..~2 ('m' = 1.0), one char per 0.1s, looping. Dynamic lights only.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light")
	FString LightStyle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light")
	bool bEnabled = true;

	/**
	 * Which views render this light (see ERetroViewChannel). Default = Main View
	 * only. Clear Main View and set another channel to make a light that only
	 * URetroSceneCapture2D components with a matching channel can see — e.g. an
	 * IR illuminator visible only through a night-vision capture. Capture-only
	 * lights still consume light slots while a matching capture is rendering.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", AdvancedDisplay,
		meta = (Bitmask, BitmaskEnum = "/Script/RetroLighting.ERetroViewChannel"))
	int32 ViewChannels = RetroViewChannels::MainView;

	/**
	 * WARNING: Keeps this light at full strength regardless of view distance and
	 * gives it priority over ordinary lights when the dynamic light budget fills.
	 * Use extremely sparingly: it always consumes one slot and can displace
	 * visible lights. The hard 64-entry limit still applies.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", AdvancedDisplay,
		meta = (DisplayName = "Never Cull or Fade"))
	bool bNeverCull = false;

	/**
	 * Anti-light: darkens PROPORTIONALLY with the same falloff — Intensity is
	 * the fraction of light removed at the center (1 = black, 0.3 = dim by
	 * 30%), so it scales with the local light level instead of clipping to a
	 * black blob. Use to remove leaks and carve dark areas. Affects everything
	 * in range, including GlobalAmbient (Dynamic anti-lights only — a baked
	 * one can only darken baked light).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light", meta = (DisplayName = "Anti-Light (Negative)"))
	bool bNegative = false;

	/**
	 * Adds a bigger, dimmer wash around the light, giving the HROT-style
	 * two-band look (hot core + room-filling wash) from one placed light. The
	 * wash is centered on the light (spotlights: where the beam lands), folds
	 * into the light's own budget slot, and follows LightStyle/enable state.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light")
	bool bAmbientLight = false;

	/** Ambient companion radius = Radius * this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light",
		meta = (ClampMin = "1.0", ClampMax = "16.0", EditCondition = "bAmbientLight"))
	float AmbientRadiusScale = 3.f;

	/** Ambient companion intensity = Intensity * this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light",
		meta = (ClampMin = "0.0", ClampMax = "4.0", EditCondition = "bAmbientLight"))
	float AmbientIntensityScale = 0.25f;

	/**
	 * Optional audio component (on this actor) whose volume follows the light:
	 * silent while the light is off, scaled by the LightStyle brightness while
	 * on — a flickering light gets a matching flickering hum. Driven every
	 * frame off the same style clock the renderer uses, so light and sound
	 * step together.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light|Audio",
		meta = (UseComponentPicker, AllowedClasses = "/Script/Engine.AudioComponent"))
	FComponentReference AudioComponent;

	/** Volume multiplier applied on top of the on/off + style scale. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Retro Light|Audio",
		meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float AudioVolumeScale = 1.f;

	/**
	 * Fires whenever the light's effective brightness (on-state × LightStyle)
	 * steps to a new value: each style-frame change, plus enable/disable.
	 * Steady lights only fire on enable/disable. Runs off the renderer's style
	 * clock, so it lands on the same frame the visual change does — bind this
	 * to play a fluorescent blink sound, spawn a spark, etc. NewBrightness of
	 * 0 means the light just went dark; compare with OldBrightness to react
	 * only to upward or downward steps.
	 */
	UPROPERTY(BlueprintAssignable, Category = "Retro Light")
	FRetroLightBrightnessChanged OnBrightnessChanged;

	/**
	 * Per-tick style output: pushes volume into the linked audio component and
	 * broadcasts OnBrightnessChanged on steps. Called by the subsystem.
	 */
	void TickStyleOutput(double StyleTimeSeconds);

	/** Evaluate this light's style pattern at the given style-clock time. 1.0 when steady. */
	float EvaluateStyle(double StyleTimeSeconds) const;

	/**
	 * Center for the ambient companion. Omni lights: the light origin. Spotlights:
	 * where the beam lands (WorldStatic line trace down the axis, clamped to
	 * Radius) so the wash reads as first bounce. Cached until the light moves.
	 */
	FVector GetAmbientWashLocation();

	/** Drop the cached bounce trace (e.g. level geometry changed under a static light). */
	void InvalidateAmbientWashCache() { CachedWashRadius = -1.f; }

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

private:
	TWeakObjectPtr<UAudioComponent> CachedAudioComponent;
	/** Last effective brightness seen by TickStyleOutput; -1 = not yet sampled. */
	float LastStyleOutput = -1.f;
	FVector CachedWashLocation = FVector::ZeroVector;
	FVector CachedWashOrigin = FVector::ZeroVector;
	FVector CachedWashDir = FVector::ForwardVector;
	float CachedWashRadius = -1.f;
};
