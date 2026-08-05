#include "RetroLightingSubsystem.h"

#include "RetroLighting.h"
#include "RetroEnvironmentActor.h"
#include "RetroEnvironmentShader.h"
#include "RetroEnvironmentViewExtension.h"
#include "RetroLightComponent.h"
#include "RetroLightingSettings.h"
#include "RetroSkylightActor.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "SceneViewExtension.h"
#include "Stats/Stats.h"

DECLARE_STATS_GROUP(TEXT("Retro Lighting"), STATGROUP_RetroLighting, STATCAT_Advanced);
DECLARE_DWORD_COUNTER_STAT(TEXT("Registered Lights"), STAT_RetroLightingRegisteredLights, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("Enabled Lights"), STAT_RetroLightingEnabledLights, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("In-Range Candidates"), STAT_RetroLightingInRangeCandidates, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("Distance-Culled Lights"), STAT_RetroLightingDistanceCulledLights, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("Budget-Dropped Lights"), STAT_RetroLightingBudgetDroppedLights, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("Uploaded Light Entries"), STAT_RetroLightingUploadedEntries, STATGROUP_RetroLighting);
DECLARE_DWORD_COUNTER_STAT(TEXT("Maximum Light Entries"), STAT_RetroLightingMaximumEntries, STATGROUP_RetroLighting);

DECLARE_CYCLE_STAT(TEXT("Subsystem Tick"), STAT_RetroLightingTick, STATGROUP_RetroLighting);
DECLARE_CYCLE_STAT(TEXT("Gather and Cull"), STAT_RetroLightingGatherAndCull, STATGROUP_RetroLighting);
DECLARE_CYCLE_STAT(TEXT("Sort Candidates"), STAT_RetroLightingSortCandidates, STATGROUP_RetroLighting);
DECLARE_CYCLE_STAT(TEXT("Pack and Upload MPC"), STAT_RetroLightingPackAndUpload, STATGROUP_RetroLighting);

static TAutoConsoleVariable<int32> CVarRetroFullbright(
	TEXT("RetroLighting.Fullbright"),
	0,
	TEXT("1 = override GlobalAmbient with white on all retro materials so dark areas are navigable (Quake r_fullbright)."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarRetroVertexLighting(
	TEXT("RetroLighting.VertexLighting"),
	0,
	TEXT("1 = evaluate the retro light loop per vertex (Gouraud) instead of per pixel.\n")
	TEXT("Much cheaper on dense scenes and period-authentic, but lighting bands across\n")
	TEXT("large polygons and tight spotlights can slip between vertices. Live toggle;\n")
	TEXT("no recompile."),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarRetroDiffuseMode(
	TEXT("RetroLighting.DiffuseMode"),
	0,
	TEXT("Normal-facing term applied to retro lights (experimental).\n")
	TEXT("  0 = None (default) — position-only falloff, the original look.\n")
	TEXT("  1 = Half Lambert — (N.L * 0.5 + 0.5)^2, never fully dark.\n")
	TEXT("  2 = Lambert — saturate(N.L), for comparison.\n")
	TEXT("Ambient companion entries and anti-lights always stay omnidirectional."),
	ECVF_Default);

#if WITH_EDITOR
bool URetroLightingSubsystem::bEditorViewportUnlit = false;
#endif

FLinearColor URetroLightingSubsystem::GetEffectiveGlobalAmbient(const TOptional<FLinearColor>& AmbientOverride)
{
	UWorld* World = GetWorld();
	bool bFullbright = CVarRetroFullbright.GetValueOnGameThread() != 0;
#if WITH_EDITOR
	// Unlit view mode fullbrights editor worlds only.
	bFullbright |= bEditorViewportUnlit && World && World->WorldType == EWorldType::Editor;
#endif
	if (bFullbright)
	{
		return FLinearColor::White;
	}

	// Per-view override (a capture's sensor gain) beats the world's skylight
	// but not the fullbright debug modes above.
	if (AmbientOverride.IsSet())
	{
		return AmbientOverride.GetValue();
	}

	ARetroSkylight* ActiveSkylight = nullptr;
	int32 NumEnabledSkylights = 0;
	for (auto It = RegisteredSkylights.CreateIterator(); It; ++It)
	{
		ARetroSkylight* Skylight = It->Get();
		if (!IsValid(Skylight) || Skylight->IsActorBeingDestroyed() || Skylight->GetWorld() != World)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!Skylight->bEnabled)
		{
			continue;
		}

		++NumEnabledSkylights;
		if (!ActiveSkylight)
		{
			ActiveSkylight = Skylight;
		}
	}

	if (NumEnabledSkylights > 1 && !bWarnedMultipleSkylights)
	{
		bWarnedMultipleSkylights = true;
		UE_LOG(LogRetroLighting, Warning,
			TEXT("World '%s' has multiple enabled Retro Skylights; '%s' is providing ambient light."),
			*GetNameSafe(World), *GetNameSafe(ActiveSkylight));
	}

	return ActiveSkylight
		? ActiveSkylight->GetAmbientLight()
		: GetDefault<URetroLightingSettings>()->GlobalAmbient;
}

void URetroLightingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ResolveCollection();
	EnvironmentViewExtension = FSceneViewExtensions::NewExtension<FRetroEnvironmentViewExtension>(GetWorld());
}

void URetroLightingSubsystem::Deinitialize()
{
	if (EnvironmentViewExtension)
	{
		EnvironmentViewExtension->UpdateSettings_GameThread(FRetroEnvironmentRenderSettings());
		EnvironmentViewExtension.Reset();
	}
	RegisteredLights.Empty();
	RegisteredSkylights.Empty();
	RegisteredEnvironments.Empty();
	LightDataCollection = nullptr;
	Super::Deinitialize();
}

void URetroLightingSubsystem::ResolveCollection()
{
	LightDataCollection = LoadObject<UMaterialParameterCollection>(nullptr, RetroLightingChannel::GetCollectionPath());
	if (!LightDataCollection)
	{
		if (!bWarnedMissingCollection)
		{
			bWarnedMissingCollection = true;
			UE_LOG(LogRetroLighting, Warning,
				TEXT("MPC_RetroLightData not found (%s) — run Tools > Retro Lighting > Create/Repair Retro Material Assets. Lighting data will not update until it exists."),
				RetroLightingChannel::GetCollectionPath());
		}
		return;
	}

	// Startup self-test for the hack surface (see RetroLightingChannel.h): the
	// generated shader code indexes the collection's uniform buffer by layout,
	// so a drifted asset must fail loudly instead of lighting garbage.
	FString LayoutError;
	if (!RetroLightingChannel::ValidateCollection(LightDataCollection, LayoutError))
	{
		UE_LOG(LogRetroLighting, Error,
			TEXT("MPC_RetroLightData layout mismatch (%s) — run Tools > Retro Lighting > Create/Repair Retro Material Assets. Lighting data disabled for world '%s'."),
			*LayoutError, *GetNameSafe(GetWorld()));
		LightDataCollection = nullptr;
	}
}

#if WITH_EDITOR
void URetroLightingSubsystem::RefreshEditorLights()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor)
	{
		return;
	}

	RegisteredLights.Reset();
	RegisteredSkylights.Reset();
	RegisteredEnvironments.Reset();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			continue;
		}
		if (ARetroSkylight* Skylight = Cast<ARetroSkylight>(Actor))
		{
			RegisteredSkylights.Add(Skylight);
		}
		if (ARetroEnvironment* Environment = Cast<ARetroEnvironment>(Actor))
		{
			RegisteredEnvironments.Add(Environment);
		}

		TInlineComponentArray<URetroLightComponent*> LightComps(Actor);
		for (URetroLightComponent* Light : LightComps)
		{
			if (IsValid(Light) && Light->IsRegistered() && Light->GetWorld() == World)
			{
				// Editor geometry can move under a stationary light; re-trace
				// the spotlight wash on this same 1 Hz cadence.
				Light->InvalidateAmbientWashCache();
				RegisteredLights.Add(Light);
			}
		}
	}
}
#endif

bool URetroLightingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::Editor;
}

TStatId URetroLightingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(URetroLightingSubsystem, STATGROUP_Tickables);
}

void URetroLightingSubsystem::RegisterLight(URetroLightComponent* Light)
{
	if (Light)
	{
		RegisteredLights.AddUnique(Light);
	}
}

void URetroLightingSubsystem::UnregisterLight(URetroLightComponent* Light)
{
	RegisteredLights.Remove(Light);
}

void URetroLightingSubsystem::RegisterSkylight(ARetroSkylight* Skylight)
{
	if (Skylight)
	{
		RegisteredSkylights.AddUnique(Skylight);
	}
}

void URetroLightingSubsystem::UnregisterSkylight(ARetroSkylight* Skylight)
{
	RegisteredSkylights.Remove(Skylight);
}

void URetroLightingSubsystem::RegisterEnvironment(ARetroEnvironment* Environment)
{
	if (Environment)
	{
		RegisteredEnvironments.AddUnique(Environment);
		UpdateEnvironment();
	}
}

void URetroLightingSubsystem::UnregisterEnvironment(ARetroEnvironment* Environment)
{
	RegisteredEnvironments.Remove(Environment);
	UpdateEnvironment();
}

ARetroEnvironment* URetroLightingSubsystem::GetActiveEnvironment()
{
	UWorld* World = GetWorld();
	ARetroEnvironment* ActiveEnvironment = nullptr;
	int32 NumEnabled = 0;
	for (auto It = RegisteredEnvironments.CreateIterator(); It; ++It)
	{
		ARetroEnvironment* Environment = It->Get();
		if (!IsValid(Environment) || Environment->IsActorBeingDestroyed() || Environment->GetWorld() != World)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!Environment->bEnabled || (!Environment->bSkyEnabled && !Environment->bFogEnabled))
		{
			continue;
		}

		++NumEnabled;
		if (!ActiveEnvironment)
		{
			ActiveEnvironment = Environment;
		}
	}

	if (NumEnabled > 1 && !bWarnedMultipleEnvironments)
	{
		bWarnedMultipleEnvironments = true;
		UE_LOG(LogRetroLighting, Warning,
			TEXT("World '%s' has multiple enabled Retro Environments; '%s' is providing sky and fog."),
			*GetNameSafe(World), *GetNameSafe(ActiveEnvironment));
	}
	return ActiveEnvironment;
}

bool URetroLightingSubsystem::HasActiveEnvironment()
{
	return GetActiveEnvironment() != nullptr;
}

void URetroLightingSubsystem::UpdateEnvironment()
{
	if (EnvironmentViewExtension)
	{
		EnvironmentViewExtension->UpdateSettings_GameThread(
			MakeRetroEnvironmentRenderSettings(GetActiveEnvironment()));
	}
}

void URetroLightingSubsystem::Tick(float DeltaTime)
{
	SCOPE_CYCLE_COUNTER(STAT_RetroLightingTick);
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	StyleClock += DeltaTime;
	// Banked (not assigned) so frames whose upload bails early — e.g. the MPC
	// asset not resolved yet — still count toward the slot crossfades.
	PendingFadeDelta += DeltaTime;

	// Light-linked audio and brightness-step events run off the same clock as
	// the render upload so they land in step with the light. All registered
	// lights, not just the ones that survive culling — an off-screen light
	// should still hum and blink.
	for (const TWeakObjectPtr<URetroLightComponent>& WeakLight : RegisteredLights)
	{
		if (URetroLightComponent* Light = WeakLight.Get())
		{
			Light->TickStyleOutput(StyleClock);
		}
	}
	UpdateEnvironment();

	// Editor worlds have no BeginPlay; re-scan periodically so lights edited
	// while editing update without a PIE round-trip.
	if (World->WorldType == EWorldType::Editor)
	{
		EditorRescanCountdown -= DeltaTime;
		if (EditorRescanCountdown <= 0.f)
		{
			EditorRescanCountdown = 1.f;
#if WITH_EDITOR
			RefreshEditorLights();
			if (!LightDataCollection)
			{
				// The factory may have created the asset since Initialize.
				ResolveCollection();
			}
#endif
		}
	}

	UploadLightData();
}

void URetroLightingSubsystem::RenderViewWithLighting(int32 ViewMask, const FVector& ViewOrigin,
	TOptional<FLinearColor> AmbientOverride, TFunctionRef<void()> RenderView)
{
	if (!ensureMsgf(!bInPerViewRender, TEXT("RenderViewWithLighting must not be called reentrantly.")))
	{
		RenderView();
		return;
	}

	// Swap in the view's data, render, swap main-view data straight back —
	// synchronously, because by now this frame's normal upload has usually
	// already happened and whatever is left in the collection instance is what
	// the main view renders with at end of frame. RenderView is responsible
	// for flushing the pending MPC update before rendering (CaptureScene does:
	// hack surface #5); the restore rides the ordinary end-of-frame flush.
	bInPerViewRender = true;
	UploadLightData(ViewMask, ViewOrigin, AmbientOverride, /*bUpdateStats=*/false);
	RenderView();
	UploadLightData();
	bInPerViewRender = false;
}

void URetroLightingSubsystem::UploadLightData(int32 ViewMask, TOptional<FVector> ViewOriginOverride,
	TOptional<FLinearColor> AmbientOverride, bool bUpdateStats)
{
	// These counters are a snapshot of the most recently processed world's
	// MAIN view (capture uploads skip them). Clear upload-dependent values
	// first so an unavailable MPC cannot leave stale data on screen.
	if (bUpdateStats)
	{
		SET_DWORD_STAT(STAT_RetroLightingRegisteredLights, RegisteredLights.Num());
		SET_DWORD_STAT(STAT_RetroLightingEnabledLights, 0);
		SET_DWORD_STAT(STAT_RetroLightingInRangeCandidates, 0);
		SET_DWORD_STAT(STAT_RetroLightingDistanceCulledLights, 0);
		SET_DWORD_STAT(STAT_RetroLightingBudgetDroppedLights, 0);
		SET_DWORD_STAT(STAT_RetroLightingUploadedEntries, 0);
		SET_DWORD_STAT(STAT_RetroLightingMaximumEntries, MAX_RETRO_LIGHTS);
	}

	UWorld* World = GetWorld();
	if (!World || !LightDataCollection)
	{
		return;
	}
	UMaterialParameterCollectionInstance* Instance = World->GetParameterCollectionInstance(LightDataCollection);
	if (!Instance)
	{
		return;
	}

	// Gather enabled runtime lights, fade them out by view distance to free
	// slots, and fill the channel by estimated view contribution when the
	// budget overflows. Main-view selection adds hysteresis (slot holders win
	// near-ties) and a crossfade on slot wins/losses so churn never pops;
	// capture views are one-shot renders around their own origin and select
	// purely by score at full strength.
	const URetroLightingSettings* Settings = GetDefault<URetroLightingSettings>();
	const float CullDistance = Settings->LightCullDistance;
	const float FadeBand = FMath::Max(Settings->LightFadeBand, 1.f);
	const bool bMainView = !ViewOriginOverride.IsSet();

	// Distance floor so a light on top of the camera doesn't score infinite,
	// score bonus that keeps current slot holders ahead in near-ties, and the
	// slots ordinary winners leave free so evicted lights can crossfade out
	// even when the budget is full. Never-cull lights may use the headroom.
	const float MinScoreDistance = 100.f;
	const float ResidentScoreBonus = 1.25f;
	const int32 TransitionHeadroom = 4;

	FVector ViewOrigin = FVector::ZeroVector;
	bool bHasView = false;
	if (ViewOriginOverride.IsSet())
	{
		// A capture culls around its own location — it may be nowhere near
		// the player's view.
		ViewOrigin = ViewOriginOverride.GetValue();
		bHasView = true;
	}
	else if (World->ViewLocationsRenderedLastFrame.Num() > 0)
	{
		ViewOrigin = World->ViewLocationsRenderedLastFrame[0];
		bHasView = true;
	}

	struct FCandidate
	{
		URetroLightComponent* Light = nullptr;
		float Fade = 1.f;
		float EdgeDistance = 0.f; // view distance minus outermost radius
		float Score = 0.f;        // estimated view contribution — slot priority
		float SlotFade = 1.f;     // slot-transition crossfade (main view only)
		bool bNeverCull = false;
		bool bSelected = false;
	};
	TArray<FCandidate> Candidates;
	Candidates.Reserve(RegisteredLights.Num());
	int32 NumEnabled = 0;
	int32 NumDistanceCulled = 0;

	{
		SCOPE_CYCLE_COUNTER(STAT_RetroLightingGatherAndCull);
		for (auto It = RegisteredLights.CreateIterator(); It; ++It)
		{
			URetroLightComponent* Light = It->Get();
			AActor* Owner = Light ? Light->GetOwner() : nullptr;
			if (!IsValid(Light) || !Light->IsRegistered() || Light->GetWorld() != World ||
				!IsValid(Owner) || Owner->IsActorBeingDestroyed())
			{
				It.RemoveCurrent();
				continue;
			}
			if (!Light->bEnabled || (Light->ViewChannels & ViewMask) == 0)
			{
				continue;
			}
			++NumEnabled;
			FCandidate Candidate;
			Candidate.Light = Light;
			Candidate.bNeverCull = Light->bNeverCull;
			if (bHasView)
			{
				const float MaxRadius = Light->Radius *
					(Light->bAmbientLight ? FMath::Max(Light->AmbientRadiusScale, 1.f) : 1.f);
				Candidate.EdgeDistance = static_cast<float>(
					FVector::Dist(ViewOrigin, Light->GetComponentLocation())) - MaxRadius;
				if (CullDistance > 0.f && !Candidate.bNeverCull)
				{
					Candidate.Fade = 1.f - FMath::Clamp(
						(Candidate.EdgeDistance - (CullDistance - FadeBand)) / FadeBand, 0.f, 1.f);
					if (Candidate.Fade <= 0.f)
					{
						++NumDistanceCulled;
						continue; // Out of range — expected, not a budget warning.
					}
				}
			}

			// Estimated contribution at the view: base intensity (style clock
			// excluded so flicker patterns don't reorder slots every 0.1s)
			// times color luminance over squared distance; ambient companions
			// add their wash. Distance alone ranks a nearby candle over a
			// bright fixture a step farther — this keeps what the eye would miss.
			const float Luminance = Light->Color.GetLuminance();
			const float AmbientBoost = Light->bAmbientLight ? 1.f + Light->AmbientIntensityScale : 1.f;
			const float ScoreDistance = FMath::Max(Candidate.EdgeDistance, MinScoreDistance);
			Candidate.Score = Light->Intensity * Luminance * AmbientBoost * Candidate.Fade
				/ (ScoreDistance * ScoreDistance);
			if (bMainView && SlotFades.FindRef(Light) > 0.f)
			{
				Candidate.Score *= ResidentScoreBonus;
			}
			Candidates.Add(Candidate);
		}
	}
	if (bUpdateStats)
	{
		SET_DWORD_STAT(STAT_RetroLightingRegisteredLights, RegisteredLights.Num());
		SET_DWORD_STAT(STAT_RetroLightingEnabledLights, NumEnabled);
		SET_DWORD_STAT(STAT_RetroLightingInRangeCandidates, Candidates.Num());
		SET_DWORD_STAT(STAT_RetroLightingDistanceCulledLights, NumDistanceCulled);
	}

	// Never-cull lights win slots first; ordinary lights rank by contribution.
	{
		SCOPE_CYCLE_COUNTER(STAT_RetroLightingSortCandidates);
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			return A.bNeverCull != B.bNeverCull ? A.bNeverCull : A.Score > B.Score;
		});
	}

	// Setting a parameter is a no-op when the value is unchanged, and changed
	// values batch into ONE deferred uniform buffer update per frame — so the
	// whole frame's data (rows + Meta count) lands atomically.
	const auto SetRow = [Instance](int32 Entry, int32 Row, const FLinearColor& Value)
	{
		Instance->SetVectorParameterValue(RetroLightingChannel::GetLightRowParamName(Entry, Row), Value);
	};

	int32 NumLights = 0;
	int32 NumSkipped = 0;

	// Rides along in each entry's axis row (see RetroLightingChannel.h) rather
	// than in Meta, so individual entries can opt out — the ambient companions
	// below stay omnidirectional whatever the mode is.
	const float DiffuseMode = static_cast<float>(
		FMath::Clamp(CVarRetroDiffuseMode.GetValueOnGameThread(), 0, 2));

	// Every light fits in one entry: ambient washes fold into the core entry
	// (composite modes 2/3 — see RetroLightingCommon.ush).

	// Selection pass: winners reserve entries best-score-first. On the main
	// view ordinary winners stop TransitionHeadroom short of the cap so lights
	// they evict keep an entry to crossfade out in; never-cull lights (sorted
	// first) may fill every slot.
	const int32 OrdinaryCap = bMainView
		? MAX_RETRO_LIGHTS - TransitionHeadroom
		: MAX_RETRO_LIGHTS;
	int32 NumReserved = 0;
	for (FCandidate& Candidate : Candidates)
	{
		const int32 Cap = Candidate.bNeverCull ? MAX_RETRO_LIGHTS : OrdinaryCap;
		if (NumReserved >= Cap)
		{
			++NumSkipped;
			continue; // Keep counting skips for the budget-dropped stat.
		}
		++NumReserved;
		Candidate.bSelected = true;
	}

	// Advance the slot crossfades: winners ramp in, losers ramp out and keep
	// rendering (in the headroom) until they reach zero. Only the frame's
	// first main-view upload consumes banked time — the post-capture restore
	// re-runs with a zero step and reproduces identical fades.
	if (bMainView)
	{
		const float TransitionTime = Settings->LightTransitionTime;
		const float FadeStep = TransitionTime > 0.f ? PendingFadeDelta / TransitionTime : 1.f;
		PendingFadeDelta = 0.f;

		TSet<TWeakObjectPtr<URetroLightComponent>> SelectedSet;
		for (FCandidate& Candidate : Candidates)
		{
			if (!Candidate.bSelected)
			{
				continue;
			}
			SelectedSet.Add(Candidate.Light);
			float& SlotFade = SlotFades.FindOrAdd(Candidate.Light);
			SlotFade = Candidate.bNeverCull ? 1.f : FMath::Min(SlotFade + FadeStep, 1.f);
			Candidate.SlotFade = SlotFade;
		}
		for (auto It = SlotFades.CreateIterator(); It; ++It)
		{
			if (!It->Key.IsValid())
			{
				It.RemoveCurrent();
				continue;
			}
			if (SelectedSet.Contains(It->Key))
			{
				continue;
			}
			It->Value -= FadeStep;
			if (It->Value <= 0.f)
			{
				It.RemoveCurrent();
			}
		}
		for (FCandidate& Candidate : Candidates)
		{
			if (!Candidate.bSelected)
			{
				Candidate.SlotFade = SlotFades.FindRef(Candidate.Light);
			}
		}
	}

	SCOPE_CYCLE_COUNTER(STAT_RetroLightingPackAndUpload);
	const auto PackCandidate = [&](const FCandidate& Candidate)
	{
		URetroLightComponent* Light = Candidate.Light;
		const FVector Pos = Light->GetComponentLocation();
		const float StyleScale = Light->EvaluateStyle(StyleClock);
		const float Sign = Light->bNegative ? -1.f : 1.f;
		const FLinearColor Col = Light->Color *
			(Light->Intensity * StyleScale * Candidate.Fade * Candidate.SlotFade * Sign);
		const float SignedExponent = Light->GetSignedFalloffExponent();

		// Extra row mode selector (w): 0 omni, 1 spotlight (y/z = cone cosines),
		// 2 omni composite ambient (y/z = wash intensity/radius scales),
		// 3 spot composite ambient (cone cosines keep y/z; the wash parameters
		// ride in the axis row — see RetroLightingCommon.ush). Anti-lights
		// compose the same way; the shader folds their wash into DarkMul.
		const bool bSpotComposite = Light->bAmbientLight && Light->bSpotlight;
		const bool bOmniComposite = Light->bAmbientLight && !Light->bSpotlight;
		const float SpotFlag = Light->bSpotlight ? (bSpotComposite ? 3.f : 1.f) : 0.f;
		const float CosInner = Light->bSpotlight ? Light->GetSpotCosInner() : 1.f;
		const float CosOuter = Light->bSpotlight ? Light->GetSpotCosOuter() : 1.f;
		const FVector Dir = Light->GetSpotDirection();

		FLinearColor AxisRow(
			static_cast<float>(Dir.X), static_cast<float>(Dir.Y), static_cast<float>(Dir.Z), DiffuseMode);
		if (bSpotComposite)
		{
			// The wash center rides in the axis length (it always sits on the
			// beam axis); s/k quantize into w next to the diffuse mode as an
			// exact float32 integer. Layout comment in RetroLightingCommon.ush.
			const float WashDist = FMath::Max(
				static_cast<float>(FVector::Dist(Pos, Light->GetAmbientWashLocation())), 1.f);
			const int32 SQ = FMath::Clamp(FMath::RoundToInt(Light->AmbientIntensityScale * 100.f), 0, 400);
			const int32 KQ = FMath::Clamp(FMath::RoundToInt((Light->AmbientRadiusScale - 1.f) * 20.f), 0, 300);
			const int32 Packed = static_cast<int32>(DiffuseMode) + 4 * (SQ + 401 * KQ);
			AxisRow = FLinearColor(
				static_cast<float>(Dir.X) * WashDist,
				static_cast<float>(Dir.Y) * WashDist,
				static_cast<float>(Dir.Z) * WashDist,
				static_cast<float>(Packed));
		}

		SetRow(NumLights, 0, FLinearColor(
			static_cast<float>(Pos.X), static_cast<float>(Pos.Y), static_cast<float>(Pos.Z), Light->Radius));
		SetRow(NumLights, 1, FLinearColor(Col.R, Col.G, Col.B, SignedExponent));
		SetRow(NumLights, 2, bOmniComposite
			? FLinearColor(Light->VerticalFalloff, Light->AmbientIntensityScale, Light->AmbientRadiusScale, 2.f)
			: FLinearColor(Light->VerticalFalloff, CosInner, CosOuter, SpotFlag));
		SetRow(NumLights, 3, AxisRow);
		++NumLights;
	};

	for (const FCandidate& Candidate : Candidates)
	{
		if (Candidate.bSelected)
		{
			PackCandidate(Candidate);
		}
	}
	// Evicted-but-still-fading lights fill whatever is left (usually the
	// reserved headroom), best-score-first. Dropping one that no longer fits
	// is fine — it is already partway to zero.
	if (bMainView)
	{
		for (const FCandidate& Candidate : Candidates)
		{
			if (!Candidate.bSelected && Candidate.SlotFade > 0.f &&
				NumLights < MAX_RETRO_LIGHTS)
			{
				PackCandidate(Candidate);
			}
		}
	}

	if (bUpdateStats)
	{
		SET_DWORD_STAT(STAT_RetroLightingBudgetDroppedLights, NumSkipped);
		SET_DWORD_STAT(STAT_RetroLightingUploadedEntries, NumLights);
	}

	if (NumSkipped > 0 && !bWarnedTooManyLights)
	{
		bWarnedTooManyLights = true;
		UE_LOG(LogRetroLighting, Warning,
			TEXT("Retro light slots exhausted in world '%s' — %d in-range light(s) dropped (cap %d entries)."),
			*GetNameSafe(World), NumSkipped, MAX_RETRO_LIGHTS);
	}

	// Meta last: rgb = effective ambient, a = entry count, +0.5 when the light
	// loop should run per vertex (Gouraud) — the generated material contains
	// both stage nodes and this flag selects which one runs. Stale rows past
	// the count are never read by the shader, so they don't need zeroing.
	const float VertexFlag = CVarRetroVertexLighting.GetValueOnGameThread() != 0 ? 0.5f : 0.f;
	const FLinearColor GlobalAmbient = GetEffectiveGlobalAmbient(AmbientOverride);
	Instance->SetVectorParameterValue(RetroLightingChannel::GetMetaParamName(),
		FLinearColor(GlobalAmbient.R, GlobalAmbient.G, GlobalAmbient.B,
			static_cast<float>(NumLights) + VertexFlag));
}
