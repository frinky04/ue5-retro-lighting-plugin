#include "RetroSceneCapture2D.h"

#include "RetroLighting.h"
#include "RetroLightingSubsystem.h"

#include "Engine/World.h"

URetroSceneCapture2D::URetroSceneCapture2D()
{
	ViewChannels = RetroViewChannels::MainView | static_cast<int32>(ERetroViewChannel::Channel1);
	bCaptureEveryFrame = false;
	bCaptureOnMovement = false;
	CaptureSource = ESceneCaptureSource::SCS_FinalColorHDR;
}

void URetroSceneCapture2D::EnforceManualCapture()
{
	if (bCaptureEveryFrame || bCaptureOnMovement)
	{
		if (!bWarnedAutoCapture)
		{
			bWarnedAutoCapture = true;
			UE_LOG(LogRetroLighting, Warning,
				TEXT("%s: bCaptureEveryFrame/bCaptureOnMovement render outside the retro light-data swap and are forced off. Use 'Capture Every Frame (Retro)' or call CaptureRetroScene()."),
				*GetPathName());
		}
		bCaptureEveryFrame = false;
		bCaptureOnMovement = false;
	}
}

void URetroSceneCapture2D::CaptureRetroScene()
{
	EnforceManualCapture();

	UWorld* World = GetWorld();
	URetroLightingSubsystem* Subsystem = World ? World->GetSubsystem<URetroLightingSubsystem>() : nullptr;
	if (!Subsystem)
	{
		// Unsupported world (preview/thumbnail): plain capture, collection defaults.
		CaptureScene();
		return;
	}

	const bool bFinalColorSource =
		CaptureSource == ESceneCaptureSource::SCS_FinalColorLDR ||
		CaptureSource == ESceneCaptureSource::SCS_FinalColorHDR ||
		CaptureSource == ESceneCaptureSource::SCS_FinalToneCurveHDR;
	if (!bFinalColorSource && Subsystem->HasActiveEnvironment() && !bWarnedNonFinalCaptureSource)
	{
		bWarnedNonFinalCaptureSource = true;
		UE_LOG(LogRetroLighting, Warning,
			TEXT("%s: Retro Environment sky/fog requires a Final Color capture source. Retro lighting still applies, but this source is copied before the environment pass."),
			*GetPathName());
	}

	TOptional<FLinearColor> Ambient;
	if (bOverrideGlobalAmbient)
	{
		Ambient = GlobalAmbientOverride;
	}
	// CaptureScene flushes the pending MPC upload before rendering
	// (hack surface #5 in RetroLightingChannel.h).
	Subsystem->RenderViewWithLighting(ViewChannels, GetComponentLocation(), Ambient,
		[this] { CaptureScene(); });
}

void URetroSceneCapture2D::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	EnforceManualCapture();
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bRetroCaptureEveryFrame && TextureTarget)
	{
		if (MaxCaptureFPS > 0.f)
		{
			TimeSinceLastCapture += DeltaTime;
			const float Interval = 1.f / MaxCaptureFPS;
			if (TimeSinceLastCapture < Interval)
			{
				return;
			}
			// Carry the remainder so the average rate holds; Fmod (not -=) so a
			// long hitch can't bank multiple intervals and capture every tick
			// while it drains.
			TimeSinceLastCapture = FMath::Fmod(TimeSinceLastCapture, Interval);
		}
		CaptureRetroScene();
	}
}
