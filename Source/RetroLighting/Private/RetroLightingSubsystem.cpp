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
	// slots, and fill the channel nearest-first when the budget overflows.
	const URetroLightingSettings* Settings = GetDefault<URetroLightingSettings>();
	const float CullDistance = Settings->LightCullDistance;
	const float FadeBand = FMath::Max(Settings->LightFadeBand, 1.f);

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
		bool bNeverCull = false;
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

	// Never-cull lights win slots first; ordinary lights remain nearest-first.
	{
		SCOPE_CYCLE_COUNTER(STAT_RetroLightingSortCandidates);
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			return A.bNeverCull != B.bNeverCull ? A.bNeverCull : A.EdgeDistance < B.EdgeDistance;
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

	// Entries in the last RankFadeBand slots scale toward zero, so when the
	// budget overflows the farthest lights dim away instead of popping when
	// they lose the slot race. Only meaningful when candidates are sorted.
	const int32 RankFadeBand = 8;

	SCOPE_CYCLE_COUNTER(STAT_RetroLightingPackAndUpload);
	for (const FCandidate& Candidate : Candidates)
	{
		URetroLightComponent* Light = Candidate.Light;
		// The ambient companion (bAmbientLight) is a second entry: same spot,
		// bigger and dimmer — hot core + room wash from one placed light.
		const int32 EntriesNeeded = Light->bAmbientLight ? 2 : 1;
		if (NumLights + EntriesNeeded > MAX_RETRO_LIGHTS)
		{
			++NumSkipped;
			continue; // A smaller light later in the list may still fit.
		}

		const float RankFade = bHasView && !Candidate.bNeverCull
			? FMath::Clamp(static_cast<float>(MAX_RETRO_LIGHTS - NumLights) / RankFadeBand, 0.f, 1.f)
			: 1.f;

		const FVector Pos = Light->GetComponentLocation();
		const float StyleScale = Light->EvaluateStyle(StyleClock);
		const float Sign = Light->bNegative ? -1.f : 1.f;
		const FLinearColor Col = Light->Color * (Light->Intensity * StyleScale * Candidate.Fade * RankFade * Sign);
		const float SignedExponent = Light->GetSignedFalloffExponent();

		// Spotlight cone, packed into the extras/axis rows. w = flag; when off the
		// shader skips the cone test and the light is omnidirectional.
		const float SpotFlag = Light->bSpotlight ? 1.f : 0.f;
		const float CosInner = Light->bSpotlight ? Light->GetSpotCosInner() : 1.f;
		const float CosOuter = Light->bSpotlight ? Light->GetSpotCosOuter() : 1.f;
		const FVector Dir = Light->GetSpotDirection();

		SetRow(NumLights, 0, FLinearColor(
			static_cast<float>(Pos.X), static_cast<float>(Pos.Y), static_cast<float>(Pos.Z), Light->Radius));
		SetRow(NumLights, 1, FLinearColor(Col.R, Col.G, Col.B, SignedExponent));
		SetRow(NumLights, 2, FLinearColor(Light->VerticalFalloff, CosInner, CosOuter, SpotFlag));
		SetRow(NumLights, 3, FLinearColor(
			static_cast<float>(Dir.X), static_cast<float>(Dir.Y), static_cast<float>(Dir.Z), 0.f));
		++NumLights;

		if (Light->bAmbientLight)
		{
			// The wash is omnidirectional (bounce light scatters) and, for
			// spotlights, centered where the beam lands instead of at the fixture.
			const FLinearColor AmbCol = Col * Light->AmbientIntensityScale;
			const FVector AmbPos = Light->GetAmbientWashLocation();
			SetRow(NumLights, 0, FLinearColor(
				static_cast<float>(AmbPos.X), static_cast<float>(AmbPos.Y), static_cast<float>(AmbPos.Z),
				Light->Radius * Light->AmbientRadiusScale));
			SetRow(NumLights, 1, FLinearColor(AmbCol.R, AmbCol.G, AmbCol.B, SignedExponent));
			SetRow(NumLights, 2, FLinearColor(Light->VerticalFalloff, 1.f, 1.f, 0.f));
			SetRow(NumLights, 3, FLinearColor(0.f, 0.f, 0.f, 0.f));
			++NumLights;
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
			TEXT("Retro light slots exhausted in world '%s' — %d in-range light(s) dropped (cap %d entries; ambient companions use two)."),
			*GetNameSafe(World), NumSkipped, MAX_RETRO_LIGHTS);
	}

	// Meta last: rgb = effective ambient, a = entry count. Stale rows past the
	// count are never read by the shader, so they don't need zeroing.
	const FLinearColor GlobalAmbient = GetEffectiveGlobalAmbient(AmbientOverride);
	Instance->SetVectorParameterValue(RetroLightingChannel::GetMetaParamName(),
		FLinearColor(GlobalAmbient.R, GlobalAmbient.G, GlobalAmbient.B, static_cast<float>(NumLights)));
}
