#include "Gameplay/Interaction/GKitCameraInteractorTraceSyncComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraDirector.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Interaction/GKitInteractorComponent.h"

namespace
{
	DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraInteractorTraceSync, Log, All);

	bool HasExplicitInteractorComponentReference(const FComponentReference& Reference)
	{
		return Reference.ComponentProperty != NAME_None
			|| !Reference.PathToComponent.IsEmpty()
			|| Reference.OtherActor.IsValid();
	}
}

UGKitCameraInteractorTraceSyncComponent::UGKitCameraInteractorTraceSyncComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UGKitCameraInteractorTraceSyncComponent::BeginPlay()
{
	Super::BeginPlay();
	OwnerPawn = Cast<APawn>(GetOwner());
	if (!IsValid(OwnerPawn.Get()))
	{
		UE_LOG(LogGKitCameraInteractorTraceSync, Warning, TEXT("%s camera trace sync must be attached to a Pawn."), *GetNameSafe(GetOwner()));
		return;
	}
	TArray<UGKitCameraInteractorTraceSyncComponent*> TraceSyncs;
	OwnerPawn->GetComponents<UGKitCameraInteractorTraceSyncComponent>(TraceSyncs);
	if (TraceSyncs.Num() != 1)
	{
		UE_LOG(LogGKitCameraInteractorTraceSync, Error,
			TEXT("%s has %d Camera Interactor Trace Sync components; exactly one may own its Interactor's camera trace binding."),
			*GetNameSafe(OwnerPawn.Get()), TraceSyncs.Num());
		return;
	}

	if (!ResolveInteractor()) return;
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->OnTraceConfigurationChanged.AddUniqueDynamic(
			this, &ThisClass::HandleInteractorTraceConfigurationChanged);
	}

	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get(); IsValid(ResolvedInteractor)
		&& ResolvedInteractor->GetTraceSource() == EGKitInteractionTraceSource::SceneComponent)
	{
		BindPawnLifecycle();
		SyncControllerBinding();
	}
}

void UGKitCameraInteractorTraceSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindPawnLifecycle();
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->OnTraceConfigurationChanged.RemoveDynamic(
			this, &ThisClass::HandleInteractorTraceConfigurationChanged);
	}
	UnbindController();
	RestoreTraceSource();
	OwnerPawn.Reset();
	Interactor.Reset();
	Super::EndPlay(EndPlayReason);
}

void UGKitCameraInteractorTraceSyncComponent::BindPawnLifecycle()
{
	APawn* Pawn = OwnerPawn.Get();
	if (!IsValid(Pawn) || bLifecycleBound) return;
	Pawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::HandlePawnControllerChanged);
	Pawn->ReceiveRestartedDelegate.AddUniqueDynamic(this, &ThisClass::HandlePawnRestarted);
	bLifecycleBound = true;
}

void UGKitCameraInteractorTraceSyncComponent::UnbindPawnLifecycle()
{
	if (APawn* Pawn = OwnerPawn.Get(); IsValid(Pawn) && bLifecycleBound)
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::HandlePawnControllerChanged);
		Pawn->ReceiveRestartedDelegate.RemoveDynamic(this, &ThisClass::HandlePawnRestarted);
	}
	bLifecycleBound = false;
}

bool UGKitCameraInteractorTraceSyncComponent::ResolveInteractor()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return false;

	if (HasExplicitInteractorComponentReference(InteractorReference))
	{
		UGKitInteractorComponent* Selected = Cast<UGKitInteractorComponent>(InteractorReference.GetComponent(Owner));
		if (IsValid(Selected) && Selected->GetOwner() == Owner)
		{
			Interactor = Selected;
			return true;
		}
		UE_LOG(LogGKitCameraInteractorTraceSync, Warning, TEXT("%s has an invalid Interactor component reference."), *GetNameSafe(Owner));
		return false;
	}

	TArray<UActorComponent*> Candidates;
	Owner->GetComponents(UGKitInteractorComponent::StaticClass(), Candidates);
	if (Candidates.Num() != 1)
	{
		UE_LOG(LogGKitCameraInteractorTraceSync, Warning,
			TEXT("%s camera trace sync found %d Interactor components; it requires exactly one or an explicit InteractorReference."),
			*GetNameSafe(Owner), Candidates.Num());
		return false;
	}

	Interactor = Cast<UGKitInteractorComponent>(Candidates[0]);
	return IsValid(Interactor.Get());
}

void UGKitCameraInteractorTraceSyncComponent::BindController(APlayerController* Controller)
{
	if (BoundController.Get() == Controller && IsValid(Director.Get())) return;
	UnbindController();
	if (!IsValid(Controller) || !Controller->IsLocalController()) return;

	BoundController = Controller;
	Director = Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	if (AGKitCameraDirector* CameraDirector = Director.Get())
	{
		CameraDirector->OnActiveCameraSourceChanged.AddUniqueDynamic(this, &ThisClass::HandleActiveCameraSourceChanged);
		HandleActiveCameraSourceChanged(CameraDirector->GetActiveCameraSource(), CameraDirector->GetActiveCameraComponent());
	}
}

void UGKitCameraInteractorTraceSyncComponent::UnbindController()
{
	ClearDirector();
	BoundController.Reset();
}

void UGKitCameraInteractorTraceSyncComponent::ClearDirector()
{
	if (AGKitCameraDirector* CameraDirector = Director.Get())
	{
		CameraDirector->OnActiveCameraSourceChanged.RemoveDynamic(this, &ThisClass::HandleActiveCameraSourceChanged);
	}
	Director.Reset();
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->ClearViewpointProvider(this);
	}
}

void UGKitCameraInteractorTraceSyncComponent::RestoreTraceSource()
{
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->ClearViewpointProvider(this);
		ResolvedInteractor->ClearTraceSourceComponentOverride(this);
	}
}

void UGKitCameraInteractorTraceSyncComponent::HandlePawnControllerChanged(APawn* Pawn, AController*, AController* NewController)
{
	if (Pawn != OwnerPawn.Get()) return;
	UE_LOG(LogGKitCameraInteractorTraceSync, Log,
		TEXT("[ControllerChanged][Frame=%llu] Pawn=%s NewController=%s BoundController=%s LifecycleBound=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(NewController),
		*GetNameSafe(BoundController.Get()), bLifecycleBound);
	SyncControllerBinding();
}

void UGKitCameraInteractorTraceSyncComponent::HandlePawnRestarted(APawn* Pawn)
{
	if (Pawn == OwnerPawn.Get())
	{
		UE_LOG(LogGKitCameraInteractorTraceSync, Log,
			TEXT("[PawnRestarted][BeforeSync][Frame=%llu] Pawn=%s Controller=%s Director=%s Interactor=%s Trace=%s"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(Pawn->GetController()),
			*GetNameSafe(Director.Get()), *GetNameSafe(Interactor.Get()),
			*GetNameSafe(Interactor.IsValid() ? Interactor->GetTraceSourceComponent() : nullptr));
		// Re-apply after PawnClientRestart and the final input component setup, even if the
		// controller/source pointers are unchanged from the previous possession.
		SyncControllerBinding();
		UE_LOG(LogGKitCameraInteractorTraceSync, Log,
			TEXT("[PawnRestarted][AfterSync][Frame=%llu] Pawn=%s Controller=%s Director=%s Source=%s Camera=%s Interactor=%s Trace=%s"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(Pawn), *GetNameSafe(Pawn->GetController()),
			*GetNameSafe(Director.Get()), *GetNameSafe(Director.IsValid() ? Director->GetActiveCameraSource() : nullptr),
			*GetNameSafe(Director.IsValid() ? Director->GetActiveCameraComponent() : nullptr), *GetNameSafe(Interactor.Get()),
			*GetNameSafe(Interactor.IsValid() ? Interactor->GetTraceSourceComponent() : nullptr));
	}
}

void UGKitCameraInteractorTraceSyncComponent::SyncControllerBinding()
{
	APawn* Pawn = OwnerPawn.Get();
	APlayerController* DesiredController = IsValid(Pawn)
		? Cast<APlayerController>(Pawn->GetController())
		: nullptr;
	if (!IsValid(DesiredController) || !DesiredController->IsLocalController())
	{
		UnbindController();
		RestoreTraceSource();
		return;
	}

	if (BoundController.Get() != DesiredController || !IsValid(Director.Get()))
	{
		UnbindController();
		RestoreTraceSource();
		BindController(DesiredController);
		return;
	}

	if (AGKitCameraDirector* CameraDirector = Director.Get())
	{
		HandleActiveCameraSourceChanged(CameraDirector->GetActiveCameraSource(), CameraDirector->GetActiveCameraComponent());
	}
}

void UGKitCameraInteractorTraceSyncComponent::HandleActiveCameraSourceChanged(AActor* Source, UCameraComponent* Camera)
{
	UGKitInteractorComponent* ResolvedInteractor = Interactor.Get();
	if (!IsValid(ResolvedInteractor)) return;
	UE_LOG(LogGKitCameraInteractorTraceSync, Log,
		TEXT("[CameraSourceChanged][Frame=%llu] Pawn=%s Source=%s Camera=%s TraceMode=%d FinalViewpoint=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(OwnerPawn.Get()), *GetNameSafe(Source),
		*GetNameSafe(Camera), static_cast<int32>(ResolvedInteractor->GetTraceSource()), bUseFinalPlayerViewpoint);

	const bool bUsesSceneTrace = ResolvedInteractor->GetTraceSource() == EGKitInteractionTraceSource::SceneComponent;
	if (bUsesSceneTrace && IsValid(Camera) && Camera->GetOwner() == Source)
	{
		ResolvedInteractor->SetTraceSourceComponentOverride(Camera, this);
	}
	else
	{
		ResolvedInteractor->ClearTraceSourceComponentOverride(this);
	}

	if (bUseFinalPlayerViewpoint && bUsesSceneTrace)
	{
		ResolvedInteractor->SetViewpointProvider(FGKitInteractorViewpointProvider::CreateUObject(
			this, &ThisClass::GetFinalPlayerViewpoint), this);
	}
	else
	{
		ResolvedInteractor->ClearViewpointProvider(this);
	}
	UE_LOG(LogGKitCameraInteractorTraceSync, Log,
		TEXT("[CameraSourceApplied][Frame=%llu] Pawn=%s Source=%s Camera=%s Interactor=%s TraceMode=%d TraceComponent=%s FinalViewpointRequested=%d"),
		static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(OwnerPawn.Get()), *GetNameSafe(Source), *GetNameSafe(Camera),
		*GetNameSafe(ResolvedInteractor), static_cast<int32>(ResolvedInteractor->GetTraceSource()),
		*GetNameSafe(ResolvedInteractor->GetTraceSourceComponent()), bUseFinalPlayerViewpoint && bUsesSceneTrace);
}

void UGKitCameraInteractorTraceSyncComponent::HandleInteractorTraceConfigurationChanged()
{
	UGKitInteractorComponent* ResolvedInteractor = Interactor.Get();
	if (!IsValid(ResolvedInteractor)) return;
	if (ResolvedInteractor->GetTraceSource() != EGKitInteractionTraceSource::SceneComponent)
	{
		UnbindController();
		UnbindPawnLifecycle();
		RestoreTraceSource();
		return;
	}

	BindPawnLifecycle();
	SyncControllerBinding();
}

bool UGKitCameraInteractorTraceSyncComponent::GetFinalPlayerViewpoint(FVector& OutLocation, FRotator& OutRotation) const
{
	if (const AGKitCameraDirector* CameraDirector = Director.Get())
	{
		return CameraDirector->GetFinalPlayerViewpoint(OutLocation, OutRotation)
			&& !OutLocation.ContainsNaN() && !OutRotation.ContainsNaN();
	}
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	return false;
}
