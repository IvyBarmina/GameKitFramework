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

	bool HasExplicitComponentReference(const FComponentReference& Reference)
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

	if (!ResolveInteractor()) return;
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->OnTraceConfigurationChanged.AddUniqueDynamic(
			this, &ThisClass::HandleInteractorTraceConfigurationChanged);
	}

	OwnerPawn->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &ThisClass::HandlePawnControllerChanged);
	BindController(Cast<APlayerController>(OwnerPawn->GetController()));
}

void UGKitCameraInteractorTraceSyncComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (APawn* Pawn = OwnerPawn.Get())
	{
		Pawn->ReceiveControllerChangedDelegate.RemoveDynamic(this, &ThisClass::HandlePawnControllerChanged);
	}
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

bool UGKitCameraInteractorTraceSyncComponent::ResolveInteractor()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return false;

	if (HasExplicitComponentReference(InteractorReference))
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
		HandleActiveCameraSourceChanged(CameraDirector->GetActiveCameraSource(),
			CameraDirector->GetActiveCameraComponent(), CameraDirector->GetActiveCameraContext());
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
		ResolvedInteractor->ClearViewpointProvider();
	}
}

void UGKitCameraInteractorTraceSyncComponent::RestoreTraceSource()
{
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->ClearViewpointProvider();
		ResolvedInteractor->ClearTraceSourceComponentOverride();
	}
}

void UGKitCameraInteractorTraceSyncComponent::HandlePawnControllerChanged(APawn* Pawn, AController*, AController* NewController)
{
	if (Pawn != OwnerPawn.Get()) return;
	if (UGKitInteractorComponent* ResolvedInteractor = Interactor.Get())
	{
		ResolvedInteractor->ClearViewpointProvider();
	}
	UnbindController();
	RestoreTraceSource();
	BindController(Cast<APlayerController>(NewController));
}

void UGKitCameraInteractorTraceSyncComponent::HandleActiveCameraSourceChanged(AActor* Source, UCameraComponent* Camera, UGKitCameraContextDefinition*)
{
	UGKitInteractorComponent* ResolvedInteractor = Interactor.Get();
	if (!IsValid(ResolvedInteractor)) return;

	const bool bUsesSceneTrace = ResolvedInteractor->GetTraceSource() == EGKitInteractionTraceSource::SceneComponent;
	if (bUsesSceneTrace && IsValid(Camera) && Camera->GetOwner() == Source)
	{
		ResolvedInteractor->SetTraceSourceComponentOverride(Camera);
	}
	else
	{
		ResolvedInteractor->ClearTraceSourceComponentOverride();
	}

	if (bUseFinalPlayerViewpoint && bUsesSceneTrace)
	{
		ResolvedInteractor->SetViewpointProvider(FGKitInteractorViewpointProvider::CreateUObject(
			this, &ThisClass::GetFinalPlayerViewpoint));
	}
	else
	{
		ResolvedInteractor->ClearViewpointProvider();
	}
}

void UGKitCameraInteractorTraceSyncComponent::HandleInteractorTraceConfigurationChanged()
{
	UGKitInteractorComponent* ResolvedInteractor = Interactor.Get();
	if (!IsValid(ResolvedInteractor)) return;

	if (AGKitCameraDirector* CameraDirector = Director.Get())
	{
		HandleActiveCameraSourceChanged(CameraDirector->GetActiveCameraSource(),
			CameraDirector->GetActiveCameraComponent(), CameraDirector->GetActiveCameraContext());
	}
	else
	{
		ResolvedInteractor->ClearViewpointProvider();
		ResolvedInteractor->ClearTraceSourceComponentOverride();
	}
}

bool UGKitCameraInteractorTraceSyncComponent::GetFinalPlayerViewpoint(FVector& OutLocation, FRotator& OutRotation) const
{
	if (const AGKitCameraDirector* CameraDirector = Director.Get())
	{
		return CameraDirector->GetPlayerViewpoint(OutLocation, OutRotation)
			&& !OutLocation.ContainsNaN() && !OutRotation.ContainsNaN();
	}
	OutLocation = FVector::ZeroVector;
	OutRotation = FRotator::ZeroRotator;
	return false;
}
