#include "RetroLightingSubsystem.h"

#include "RetroLighting.h"
#include "RetroLightComponent.h"
#include "RetroLightingSettings.h"

#include "Components/ActorComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RHITypes.h"
#include "UObject/ObjectSaveContext.h"

static TAutoConsoleVariable<int32> CVarRetroFullbright(
	TEXT("RetroLighting.Fullbright"),
	0,
	TEXT("1 = override GlobalAmbient with white on all retro materials so dark areas are navigable (Quake r_fullbright)."),
	ECVF_Default);

#if WITH_EDITOR
bool URetroLightingSubsystem::bEditorViewportUnlit = false;
#endif

namespace RetroLighting
{
	static const TCHAR* WorldMasterPath = TEXT("/RetroLighting/M_RetroWorld.M_RetroWorld");
	static const FName LightDataParam(TEXT("RetroLightData"));
	static const FName NumLightsParam(TEXT("NumLights"));
	static const FName GlobalAmbientParam(TEXT("GlobalAmbient"));

	static bool HasGlobalParameterNamed(UMaterialInterface* Material, EMaterialParameterType Type, FName Name)
	{
		TArray<FMaterialParameterInfo> ParameterInfos;
		TArray<FGuid> ParameterIds;
		Material->GetAllParameterInfoOfType(Type, ParameterInfos, ParameterIds);
		for (const FMaterialParameterInfo& ParameterInfo : ParameterInfos)
		{
			if (ParameterInfo.Name == Name && ParameterInfo.Association == GlobalParameter)
			{
				return true;
			}
		}
		return false;
	}

	static bool HasRetroRuntimeParameters(UMaterialInterface* Material)
	{
		return HasGlobalParameterNamed(Material, EMaterialParameterType::Texture, LightDataParam) &&
			HasGlobalParameterNamed(Material, EMaterialParameterType::Scalar, NumLightsParam) &&
			HasGlobalParameterNamed(Material, EMaterialParameterType::Vector, GlobalAmbientParam);
	}

	static FLinearColor GetEffectiveGlobalAmbient(const UWorld* World)
	{
		bool bFullbright = CVarRetroFullbright.GetValueOnGameThread() != 0;
#if WITH_EDITOR
		// Unlit view mode fullbrights editor worlds only.
		bFullbright |= URetroLightingSubsystem::bEditorViewportUnlit &&
			World && World->WorldType == EWorldType::Editor;
#endif
		return bFullbright ? FLinearColor::White : GetDefault<URetroLightingSettings>()->GlobalAmbient;
	}

	static bool IsRetroMaterial(UMaterialInterface* Material)
	{
		if (!Material)
		{
			return false;
		}
		UMaterial* Base = Material->GetMaterial();
		if (!Base)
		{
			return false;
		}
		const FString BasePath = Base->GetPathName();
		return BasePath == WorldMasterPath || HasRetroRuntimeParameters(Material);
	}

#if WITH_EDITOR
	static UMaterialInterface* GetPersistentMaterialForAsset(UMaterialInterface* Material)
	{
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(Material))
		{
			return MID->Parent ? MID->Parent.Get() : MID->GetMaterial();
		}
		return Material;
	}
#endif
}

void URetroLightingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CreateLightDataTexture();
	RenderStateDirtyHandle = UActorComponent::MarkRenderStateDirtyEvent.AddUObject(
		this, &URetroLightingSubsystem::OnRenderStateDirty);

#if WITH_EDITOR
	if (GetWorld() && GetWorld()->WorldType == EWorldType::Editor)
	{
		PropertyChangedHandle = FCoreUObjectDelegates::OnObjectPropertyChanged.AddLambda(
			[this](UObject* Object, FPropertyChangedEvent&) { OnEditorObjectChanged(Object); });
		TransactedHandle = FCoreUObjectDelegates::OnObjectTransacted.AddLambda(
			[this](UObject* Object, const FTransactionObjectEvent&) { OnEditorObjectChanged(Object); });
		if (GEngine)
		{
			LevelActorAddedHandle = GEngine->OnLevelActorAdded().AddLambda(
				[this](AActor* Actor) { OnEditorObjectChanged(Actor); });
		}
		ObjectPreSaveHandle = FCoreUObjectDelegates::OnObjectPreSave.AddUObject(
			this, &URetroLightingSubsystem::OnObjectPreSave);
	}
#endif
}

void URetroLightingSubsystem::Deinitialize()
{
	UActorComponent::MarkRenderStateDirtyEvent.Remove(RenderStateDirtyHandle);
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
	}

#if WITH_EDITOR
	FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(PropertyChangedHandle);
	FCoreUObjectDelegates::OnObjectTransacted.Remove(TransactedHandle);
	if (GEngine)
	{
		GEngine->OnLevelActorAdded().Remove(LevelActorAddedHandle);
	}
	FCoreUObjectDelegates::OnObjectPreSave.Remove(ObjectPreSaveHandle);
#endif
	RegisteredLights.Empty();
	RegisteredMIDs.Empty();
	LightDataTexture = nullptr;
	Super::Deinitialize();
}

#if WITH_EDITOR
void URetroLightingSubsystem::OnEditorObjectChanged(UObject* Object)
{
	// Only edits that can introduce an unwrapped retro material matter.
	if (Object && (Object->IsA<UMeshComponent>() || Object->IsA<AActor>() || Object->IsA<UMaterialInterface>()))
	{
		// Defer a full frame: tools like Scythe fire many changes mid-frame
		// and need to finish their own rebuild before we wrap materials.
		// (2 = the current/imminent tick decrements, the following tick scans.)
		PendingEditorScanTicks = 2;
	}
}

void URetroLightingSubsystem::OnObjectPreSave(UObject* Object, FObjectPreSaveContext SaveContext)
{
	UStaticMesh* StaticMesh = Cast<UStaticMesh>(Object);
	if (!StaticMesh || SaveContext.IsCooking())
	{
		return;
	}

	// Tools like Scythe can copy component override materials into a new mesh.
	// Swap our editor-preview MIDs back to persistent assets before validation.
	TArray<FStaticMaterial> StaticMaterials = StaticMesh->GetStaticMaterials();
	bool bChanged = false;
	for (FStaticMaterial& StaticMaterial : StaticMaterials)
	{
		if (UMaterialInterface* Replacement =
			RetroLighting::GetPersistentMaterialForAsset(StaticMaterial.MaterialInterface))
		{
			if (Replacement != StaticMaterial.MaterialInterface)
			{
				StaticMaterial.MaterialInterface = Replacement;
				bChanged = true;
			}
		}
		if (UMaterialInterface* Replacement =
			RetroLighting::GetPersistentMaterialForAsset(StaticMaterial.OverlayMaterialInterface))
		{
			if (Replacement != StaticMaterial.OverlayMaterialInterface)
			{
				StaticMaterial.OverlayMaterialInterface = Replacement;
				bChanged = true;
			}
		}
	}

	if (bChanged)
	{
		StaticMesh->SetStaticMaterials(StaticMaterials);
		UE_LOG(LogRetroLighting, Verbose,
			TEXT("Replaced dynamic material instance(s) on static mesh '%s' before save."),
			*StaticMesh->GetPathName());
	}
}

void URetroLightingSubsystem::RefreshEditorLights()
{
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::Editor)
	{
		return;
	}

	RegisteredLights.Reset();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (!IsValid(Actor) || Actor->IsActorBeingDestroyed())
		{
			continue;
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

void URetroLightingSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	SetupWorldMaterials();
	ActorSpawnedHandle = InWorld.AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &URetroLightingSubsystem::OnActorSpawned));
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

void URetroLightingSubsystem::RegisterMaterial(UMaterialInstanceDynamic* MID)
{
	if (!MID || RegisteredMIDs.Contains(MID))
	{
		return;
	}
	RegisteredMIDs.Add(MID);
	PushParametersToMID(MID);
}

void URetroLightingSubsystem::PushParametersToMID(UMaterialInstanceDynamic* MID) const
{
	if (LightDataTexture)
	{
		MID->SetTextureParameterValue(RetroLighting::LightDataParam, LightDataTexture);
	}
	MID->SetScalarParameterValue(RetroLighting::NumLightsParam, static_cast<float>(FMath::Max(LastNumLights, 0)));
	MID->SetVectorParameterValue(RetroLighting::GlobalAmbientParam, RetroLighting::GetEffectiveGlobalAmbient(GetWorld()));
}

void URetroLightingSubsystem::CreateLightDataTexture()
{
	LightDataTexture = UTexture2D::CreateTransient(MAX_RETRO_LIGHTS, RETRO_LIGHT_TEXTURE_ROWS, PF_A32B32G32R32F);
	if (LightDataTexture)
	{
		LightDataTexture->SRGB = false;
		LightDataTexture->Filter = TF_Nearest;
		LightDataTexture->NeverStream = true;
		LightDataTexture->UpdateResource();
	}
}

void URetroLightingSubsystem::SetupWorldMaterials()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<AActor> It(World); It; ++It)
	{
		SetupActorMaterials(*It);
	}
}

void URetroLightingSubsystem::SetupActorMaterials(AActor* Actor)
{
	if (!IsValid(Actor) || Actor->IsActorBeingDestroyed() || Actor->GetWorld() != GetWorld())
	{
		return;
	}

	TInlineComponentArray<UMeshComponent*> MeshComponents(Actor);
	for (UMeshComponent* MeshComponent : MeshComponents)
	{
		SetupMeshMaterials(MeshComponent);
	}
}

void URetroLightingSubsystem::SetupMeshMaterials(UMeshComponent* MeshComponent)
{
	if (!IsValid(MeshComponent) || MeshComponent->GetWorld() != GetWorld())
	{
		return;
	}

	for (int32 Slot = 0; Slot < MeshComponent->GetNumMaterials(); ++Slot)
	{
		UMaterialInterface* Material = MeshComponent->GetMaterial(Slot);
		if (!RetroLighting::IsRetroMaterial(Material))
		{
			continue;
		}
		if (UMaterialInstanceDynamic* ExistingMID = Cast<UMaterialInstanceDynamic>(Material))
		{
			RegisterMaterial(ExistingMID);
		}
		else
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, MeshComponent);
			MeshComponent->SetMaterial(Slot, MID);
			RegisterMaterial(MID);
		}
	}
}

void URetroLightingSubsystem::OnActorSpawned(AActor* Actor)
{
	SetupActorMaterials(Actor);
}

void URetroLightingSubsystem::OnRenderStateDirty(UActorComponent& Component)
{
	if (GetWorld() && GetWorld()->WorldType != EWorldType::Editor)
	{
		SetupMeshMaterials(Cast<UMeshComponent>(&Component));
	}
}

void URetroLightingSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	StyleClock += DeltaTime;

	// Editor worlds have no BeginPlay; re-scan periodically so retro materials
	// assigned or added while editing pick up the light data without a bake/PIE.
	if (World->WorldType == EWorldType::Editor)
	{
		EditorSetupCountdown -= DeltaTime;
#if WITH_EDITOR
		// Event-triggered scans run one frame late (see OnEditorObjectChanged).
		if (PendingEditorScanTicks > 0 && --PendingEditorScanTicks == 0)
		{
			EditorSetupCountdown = 0.f;
		}
#endif
		if (EditorSetupCountdown <= 0.f)
		{
			EditorSetupCountdown = 1.f;
#if WITH_EDITOR
			RefreshEditorLights();
#endif
			SetupWorldMaterials();
		}
	}

	if (!LightDataTexture || !LightDataTexture->GetResource())
	{
		CreateLightDataTexture();
		for (auto It = RegisteredMIDs.CreateIterator(); It; ++It)
		{
			if (UMaterialInstanceDynamic* MID = It->Get())
			{
				PushParametersToMID(MID);
			}
		}
	}

	const int32 PrevNumLights = LastNumLights;
	UploadLightData();

	// Prune dead MIDs and push cheap params when they change.
	const FLinearColor GlobalAmbient = RetroLighting::GetEffectiveGlobalAmbient(World);
	const bool bNumLightsChanged = (LastNumLights != PrevNumLights);
	const bool bAmbientChanged = !GlobalAmbient.Equals(LastGlobalAmbient);
	for (auto It = RegisteredMIDs.CreateIterator(); It; ++It)
	{
		UMaterialInstanceDynamic* MID = It->Get();
		if (!MID)
		{
			It.RemoveCurrent();
			continue;
		}
		if (bNumLightsChanged)
		{
			MID->SetScalarParameterValue(RetroLighting::NumLightsParam, static_cast<float>(LastNumLights));
		}
		if (bAmbientChanged)
		{
			MID->SetVectorParameterValue(RetroLighting::GlobalAmbientParam, GlobalAmbient);
		}
	}
	LastGlobalAmbient = GlobalAmbient;
}

void URetroLightingSubsystem::UploadLightData()
{
	if (!LightDataTexture)
	{
		return;
	}

	// Gather enabled runtime lights, fade them out by view distance to free
	// slots, and fill the texture nearest-first when the budget overflows.
	const URetroLightingSettings* Settings = GetDefault<URetroLightingSettings>();
	const float CullDistance = Settings->LightCullDistance;
	const float FadeBand = FMath::Max(Settings->LightFadeBand, 1.f);

	UWorld* World = GetWorld();
	FVector ViewOrigin = FVector::ZeroVector;
	const bool bHasView = World && World->ViewLocationsRenderedLastFrame.Num() > 0;
	if (bHasView)
	{
		ViewOrigin = World->ViewLocationsRenderedLastFrame[0];
	}

	struct FCandidate
	{
		URetroLightComponent* Light = nullptr;
		float Fade = 1.f;
		float EdgeDistance = 0.f; // view distance minus outermost radius
	};
	TArray<FCandidate> Candidates;
	Candidates.Reserve(RegisteredLights.Num());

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
		if (!Light->bEnabled)
		{
			continue;
		}
		FCandidate Candidate;
		Candidate.Light = Light;
		if (bHasView)
		{
			const float MaxRadius = Light->Radius *
				(Light->bAmbientLight ? FMath::Max(Light->AmbientRadiusScale, 1.f) : 1.f);
			Candidate.EdgeDistance = static_cast<float>(
				FVector::Dist(ViewOrigin, Light->GetComponentLocation())) - MaxRadius;
			if (CullDistance > 0.f)
			{
				Candidate.Fade = 1.f - FMath::Clamp(
					(Candidate.EdgeDistance - (CullDistance - FadeBand)) / FadeBand, 0.f, 1.f);
				if (Candidate.Fade <= 0.f)
				{
					continue; // Out of range — expected, not a budget warning.
				}
			}
		}
		Candidates.Add(Candidate);
	}

	// Nearest lights win the slots.
	Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.EdgeDistance < B.EdgeDistance; });

	int32 NumLights = 0;
	int32 NumSkipped = 0;
	FVector4f* Data = new FVector4f[MAX_RETRO_LIGHTS * RETRO_LIGHT_TEXTURE_ROWS];
	FMemory::Memzero(Data, sizeof(FVector4f) * MAX_RETRO_LIGHTS * RETRO_LIGHT_TEXTURE_ROWS);

	// Entries in the last RankFadeBand slots scale toward zero, so when the
	// budget overflows the farthest lights dim away instead of popping when
	// they lose the slot race. Only meaningful when candidates are sorted.
	const int32 RankFadeBand = 8;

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

		const float RankFade = bHasView
			? FMath::Clamp(static_cast<float>(MAX_RETRO_LIGHTS - NumLights) / RankFadeBand, 0.f, 1.f)
			: 1.f;

		const FVector Pos = Light->GetComponentLocation();
		const FVector4f PosF(static_cast<float>(Pos.X), static_cast<float>(Pos.Y), static_cast<float>(Pos.Z), 0.f);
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
		const FVector4f DirF(static_cast<float>(Dir.X), static_cast<float>(Dir.Y), static_cast<float>(Dir.Z), 0.f);

		// Row 0 = position + radius, row 1 = premultiplied color + signed falloff
		// exponent, row 2 = extras (x = vertical falloff, yzw = spot cone),
		// row 3 = cone axis.
		Data[NumLights] = FVector4f(PosF.X, PosF.Y, PosF.Z, Light->Radius);
		Data[MAX_RETRO_LIGHTS + NumLights] = FVector4f(Col.R, Col.G, Col.B, SignedExponent);
		Data[MAX_RETRO_LIGHTS * 2 + NumLights] = FVector4f(Light->VerticalFalloff, CosInner, CosOuter, SpotFlag);
		Data[MAX_RETRO_LIGHTS * 3 + NumLights] = DirF;
		++NumLights;

		if (Light->bAmbientLight)
		{
			// The wash is omnidirectional (bounce light scatters) and, for
			// spotlights, centered where the beam lands instead of at the fixture.
			const FLinearColor AmbCol = Col * Light->AmbientIntensityScale;
			const FVector AmbPos = Light->GetAmbientWashLocation();
			Data[NumLights] = FVector4f(
				static_cast<float>(AmbPos.X), static_cast<float>(AmbPos.Y), static_cast<float>(AmbPos.Z),
				Light->Radius * Light->AmbientRadiusScale);
			Data[MAX_RETRO_LIGHTS + NumLights] = FVector4f(AmbCol.R, AmbCol.G, AmbCol.B, SignedExponent);
			Data[MAX_RETRO_LIGHTS * 2 + NumLights] = FVector4f(Light->VerticalFalloff, 1.f, 1.f, 0.f);
			++NumLights;
		}
	}

	if (NumSkipped > 0 && !bWarnedTooManyLights)
	{
		bWarnedTooManyLights = true;
		UE_LOG(LogRetroLighting, Warning,
			TEXT("Retro light slots exhausted in world '%s' — %d in-range light(s) dropped (cap %d entries; ambient companions use two)."),
			*GetNameSafe(GetWorld()), NumSkipped, MAX_RETRO_LIGHTS);
	}

	LastNumLights = NumLights;

	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, MAX_RETRO_LIGHTS, RETRO_LIGHT_TEXTURE_ROWS);
	LightDataTexture->UpdateTextureRegions(
		0, 1, Region,
		MAX_RETRO_LIGHTS * sizeof(FVector4f), sizeof(FVector4f),
		reinterpret_cast<uint8*>(Data),
		[](uint8* SrcData, const FUpdateTextureRegion2D* Regions)
		{
			delete[] reinterpret_cast<FVector4f*>(SrcData);
			delete Regions;
		});
}

FLinearColor URetroLightingSubsystem::SampleAmbient(const FVector& WorldPos) const
{
	// Fully dynamic lighting: the whole-object ambient is the project floor.
	return GetDefault<URetroLightingSettings>()->GlobalAmbient;
}
