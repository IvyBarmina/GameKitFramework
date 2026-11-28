#include "Camera/GKitCameraBlueprintLibrary.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Input/GKitInputRouterComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraBlueprintLibrary, Log, All);

namespace
{
	APlayerController* ResolveLocalController(AActor* Actor)
	{
		for (int32 Depth = 0; IsValid(Actor) && Depth < 8; ++Depth)
		{
			if (APlayerController* Controller = Cast<APlayerController>(Actor); IsValid(Controller) && Controller->IsLocalController()) return Controller;
			if (APawn* Pawn = Cast<APawn>(Actor))
				if (APlayerController* Controller = Cast<APlayerController>(Pawn->GetController()); IsValid(Controller) && Controller->IsLocalController()) return Controller;
			if (APlayerController* Controller = Cast<APlayerController>(Actor->GetInstigatorController()); IsValid(Controller) && Controller->IsLocalController()) return Controller;
			Actor = Actor->GetOwner();
		}
		return nullptr;
	}

	APlayerController* ResolveLocalPlayerController(UObject* WorldContextObject, APlayerController* ExplicitController)
	{
		if (IsValid(ExplicitController))
			return ExplicitController->IsLocalController() ? ExplicitController : nullptr;
		if (!IsValid(WorldContextObject) || !GEngine) return nullptr;

		UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		if (!IsValid(World)) return nullptr;

		AActor* ContextActor = Cast<AActor>(WorldContextObject);
		if (const UActorComponent* Component = Cast<UActorComponent>(WorldContextObject))
			ContextActor = Component->GetOwner();
		if (APlayerController* Controller = ResolveLocalController(ContextActor);
			IsValid(Controller) && Controller->GetWorld() == World)
			return Controller;

		UGameInstance* GameInstance = World->GetGameInstance();
		const TArray<ULocalPlayer*> Players = GameInstance ? GameInstance->GetLocalPlayers() : TArray<ULocalPlayer*>();
		if (Players.Num() == 1 && IsValid(Players[0]))
		{
			APlayerController* Controller = Players[0]->GetPlayerController(World);
			if (IsValid(Controller) && Controller->IsLocalController()) return Controller;
		}
		return nullptr;
	}
}

APlayerCameraManager* UGKitCameraBlueprintLibrary::GetPlayerCameraManagerForController(AController* Controller)
{
	APlayerController* PlayerController = Cast<APlayerController>(Controller);
	return IsValid(PlayerController) ? PlayerController->PlayerCameraManager : nullptr;
}

UGKitInputRouterComponent* UGKitCameraBlueprintLibrary::GetGKitInputRouter(
	UObject* WorldContextObject, APlayerController* PlayerController)
{
	APlayerController* LocalController = ResolveLocalPlayerController(WorldContextObject, PlayerController);
	if (!IsValid(LocalController)) return nullptr;

	TArray<UGKitInputRouterComponent*> Routers;
	LocalController->GetComponents(Routers);
	if (Routers.Num() > 1)
	{
		UE_LOG(LogGKitCameraBlueprintLibrary, Error,
			TEXT("PlayerController %s has multiple GKit Input Routers; returning None."), *GetNameSafe(LocalController));
		return nullptr;
	}
	return Routers.IsEmpty() ? nullptr : Routers[0];
}

UGKitCameraOperatorComponent* UGKitCameraBlueprintLibrary::GetCameraOperatorFromActor(AActor* Actor)
{
	if (!IsValid(Actor)) return nullptr;

	TArray<UGKitCameraOperatorComponent*> Operators;
	Actor->GetComponents(Operators);
	if (Operators.Num() > 1)
	{
		UE_LOG(LogGKitCameraBlueprintLibrary, Error,
			TEXT("Camera source %s has multiple GKit Camera Operators; select a source with one unambiguous Operator."),
			*GetNameSafe(Actor));
		return nullptr;
	}
	if (Operators.IsEmpty() || !IsValid(Operators[0]) || !Operators[0]->ResolveReferences()) return nullptr;
	return Operators[0];
}

bool UGKitCameraBlueprintLibrary::BeginInteractiveCamera(UObject* WorldContextObject, AActor* CameraSource,
	const FGKitCameraTransition& Transition, const FGKitCameraActivation& Activation,
	FGKitInteractiveCameraHandle& InteractiveHandle, FString& FailureReason,
	UObject* ScopeOwner, APlayerController* PlayerController)
{
	InteractiveHandle = FGKitInteractiveCameraHandle();
	FailureReason.Reset();
	const auto Fail = [&FailureReason](const TCHAR* Reason)
	{
		FailureReason = Reason;
		return false;
	};

	if (!IsValid(CameraSource)) return Fail(TEXT("Camera Source is required and must still be valid."));
	APlayerController* LocalController = ResolveLocalPlayerController(WorldContextObject, PlayerController);
	if (!IsValid(LocalController)) return Fail(TEXT("Could not resolve one local PlayerController; pass it explicitly."));
	AGKitCameraDirector* Director = Cast<AGKitCameraDirector>(LocalController->PlayerCameraManager);
	UGKitInputRouterComponent* InputRouter = GetGKitInputRouter(WorldContextObject, LocalController);
	if (!IsValid(Director)) return Fail(TEXT("The local PlayerController does not use a GKit Camera Director."));
	if (!IsValid(InputRouter)) return Fail(TEXT("The local PlayerController has no unique GKit Input Router."));
	if (CameraSource->GetWorld() != Director->GetWorld()) return Fail(TEXT("Camera Source must belong to the local PlayerController's World."));

	UGKitCameraOperatorComponent* Operator = GetCameraOperatorFromActor(CameraSource);
	UCameraComponent* Camera = IsValid(Operator) ? Operator->GetCamera() : nullptr;
	if (!IsValid(Operator) || !IsValid(Camera) || Camera->GetOwner() != CameraSource)
		return Fail(TEXT("Camera Source must contain one resolved GKit Camera Operator with its owned Camera Component."));

	if (!IsValid(ScopeOwner))
	{
		ScopeOwner = Cast<AActor>(WorldContextObject);
		if (!IsValid(ScopeOwner))
			if (const UActorComponent* ContextComponent = Cast<UActorComponent>(WorldContextObject))
				ScopeOwner = ContextComponent->GetOwner();
		if (!IsValid(ScopeOwner)) ScopeOwner = IsValid(WorldContextObject) ? WorldContextObject : LocalController;
	}
	if (!IsValid(ScopeOwner)) return Fail(TEXT("Scope Owner must be a valid UObject."));

	const FGuid CameraRequest = Director->UseCamera(CameraSource, Camera, Activation, Transition);
	if (!CameraRequest.IsValid()) return Fail(TEXT("Camera Director rejected the Camera Source request."));
	AActor* ScopeOwnerActor = Cast<AActor>(ScopeOwner);
	if (!ScopeOwnerActor)
		if (const UActorComponent* ScopeOwnerComponent = Cast<UActorComponent>(ScopeOwner))
			ScopeOwnerActor = ScopeOwnerComponent->GetOwner();
	if (IsValid(ScopeOwnerActor) && !Director->SetCameraRequestOwner(CameraRequest, ScopeOwnerActor))
	{
		FGKitCameraTransition ImmediateTransition;
		ImmediateTransition.BlendTime = 0.0f;
		Director->ReleaseCamera(CameraRequest, ImmediateTransition, EGKitCameraReturnMode::Resume);
		return Fail(TEXT("Camera Director could not bind the request to the Scope Owner's Actor lifetime."));
	}

	const FGuid InputRoute = InputRouter->PushCameraControl(ScopeOwner, Operator);
	if (!InputRoute.IsValid())
	{
		FGKitCameraTransition ImmediateTransition;
		ImmediateTransition.BlendTime = 0.0f;
		Director->ReleaseCamera(CameraRequest, ImmediateTransition, EGKitCameraReturnMode::Resume);
		return Fail(TEXT("Input Router rejected the temporary Look/Zoom route; the Camera request was rolled back."));
	}

	InteractiveHandle.CameraRequestHandle = CameraRequest;
	InteractiveHandle.InputRouteHandle = InputRoute;
	return true;
}

bool UGKitCameraBlueprintLibrary::EndInteractiveCamera(UObject* WorldContextObject,
	const FGKitInteractiveCameraHandle& InteractiveHandle, const FGKitCameraTransition& Transition,
	APlayerController* PlayerController)
{
	if (!InteractiveHandle.CameraRequestHandle.IsValid() && !InteractiveHandle.InputRouteHandle.IsValid()) return true;

	APlayerController* LocalController = ResolveLocalPlayerController(WorldContextObject, PlayerController);
	AGKitCameraDirector* Director = IsValid(LocalController)
		? Cast<AGKitCameraDirector>(LocalController->PlayerCameraManager) : nullptr;
	UGKitInputRouterComponent* InputRouter = GetGKitInputRouter(WorldContextObject, LocalController);

	bool bRouteReleased = !InteractiveHandle.InputRouteHandle.IsValid();
	if (InteractiveHandle.InputRouteHandle.IsValid() && IsValid(InputRouter))
	{
		// False means this exact token was already removed (for example by its owner's EndPlay).
		InputRouter->ReleaseInputRoute(InteractiveHandle.InputRouteHandle);
		bRouteReleased = true;
	}

	bool bRequestReleased = !InteractiveHandle.CameraRequestHandle.IsValid();
	if (InteractiveHandle.CameraRequestHandle.IsValid() && IsValid(Director))
	{
		bRequestReleased = !Director->IsCameraRequestRegistered(InteractiveHandle.CameraRequestHandle)
			|| Director->ReleaseCamera(InteractiveHandle.CameraRequestHandle, Transition, EGKitCameraReturnMode::Resume);
	}
	return bRouteReleased && bRequestReleased;
}

AGKitCameraDirector* UGKitCameraBlueprintLibrary::ResolveDirector(UObject* WorldContextObject,
	APlayerController* ExplicitController)
{
	APlayerController* Controller = ResolveLocalPlayerController(WorldContextObject, ExplicitController);
	if (IsValid(Controller)) return Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	UE_LOG(LogGKitCameraBlueprintLibrary, Warning,
		TEXT("Camera operation rejected: local PlayerController is ambiguous for context %s; pass it explicitly."),
		*GetNameSafe(WorldContextObject));
	return nullptr;
}

FGuid UGKitCameraBlueprintLibrary::UseCamera(UObject* Context, AActor* Source, UCameraComponent* Camera,
	const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->UseCamera(Source, Camera, Activation, Transition);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::CreateCamera(UObject* Context, const TSubclassOf<AActor> RigClass,
	const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->CreateCamera(RigClass, Activation, Transition);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::CreateCameraAtTransform(UObject* Context,
	const FTransform WorldCameraTransform, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->CreateCameraAtTransform(WorldCameraTransform);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::CreateCameraFromRig(UObject* Context, const TSubclassOf<AActor> RigClass,
	const FTransform InitialTransform, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->CreateCameraFromRig(RigClass, InitialTransform);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::CreateDefaultCinematicCamera(UObject* Context,
	const FTransform InitialTransform, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->CreateDefaultCinematicCamera(InitialTransform);
	return FGuid();
}

bool UGKitCameraBlueprintLibrary::BlendToCamera(UObject* Context, const FGuid CameraHandle,
	const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->BlendToCamera(CameraHandle, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetCreatedCameraAnchor(UObject* Context, const FGuid CameraHandle,
	const FGKitCameraTarget& Target, const bool bSnap, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SetCameraAnchor(CameraHandle, Target, bSnap);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetCreatedCameraAimTarget(UObject* Context, const FGuid CameraHandle,
	const FGKitCameraTarget& Target, const bool bSnap, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SetCameraAimTarget(CameraHandle, Target, bSnap);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetCreatedCameraScreenPosition(UObject* Context, const FGuid CameraHandle,
	const FVector2D NormalizedUV, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SetCameraScreenPosition(CameraHandle, NormalizedUV);
	return false;
}

AActor* UGKitCameraBlueprintLibrary::GetCreatedCameraSource(UObject* Context, const FGuid CameraHandle,
	APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->GetCreatedCameraSource(CameraHandle);
	return nullptr;
}

UGKitCameraOperatorComponent* UGKitCameraBlueprintLibrary::GetCreatedCameraOperator(UObject* Context,
	const FGuid CameraHandle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->GetCreatedCameraOperator(CameraHandle);
	return nullptr;
}

FGuid UGKitCameraBlueprintLibrary::RequestPawnView(UObject* Context, APawn* Pawn,
	const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestPawnView(Pawn, Activation, Transition);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::RequestTemporaryViewToTarget(UObject* Context, UObject* Target,
	const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestTemporaryViewToTarget(Target, Transition);
	return FGuid();
}

FGuid UGKitCameraBlueprintLibrary::RequestTemporaryViewToTransform(UObject* Context, const FTransform WorldTransform,
	const FGKitCameraTransition& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestTemporaryViewToTransform(WorldTransform, Transition);
	return FGuid();
}

bool UGKitCameraBlueprintLibrary::ReleaseCamera(UObject* Context, const FGuid Handle,
	const FGKitCameraTransition& Transition, APlayerController* PC, const EGKitCameraReturnMode ReturnMode)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->ReleaseCamera(Handle, Transition, ReturnMode);
	return false;
}

FGuid UGKitCameraBlueprintLibrary::PlayCameraShot(UObject* Context, const FGKitCameraShotOptions& Options, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->PlayCameraShot(Options);
	return FGuid();
}

bool UGKitCameraBlueprintLibrary::StopCameraShot(UObject* Context, const FGuid Handle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->StopCameraShot(Handle);
	return false;
}

bool UGKitCameraBlueprintLibrary::IsCameraRequestRegistered(UObject* Context, const FGuid Handle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->IsCameraRequestRegistered(Handle);
	return false;
}

bool UGKitCameraBlueprintLibrary::IsCameraTransitionComplete(UObject* Context, const FGuid Handle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->IsCameraTransitionComplete(Handle);
	return false;
}

UGKitCameraOperatorComponent* UGKitCameraBlueprintLibrary::GetActiveOperator(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetActiveOperator();
	return nullptr;
}

AActor* UGKitCameraBlueprintLibrary::GetActiveCameraSource(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetActiveCameraSource();
	return nullptr;
}

bool UGKitCameraBlueprintLibrary::GetFinalPlayerViewpoint(UObject* Context, FVector& Location, FRotator& Rotation, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetFinalPlayerViewpoint(Location, Rotation);
	Location = FVector::ZeroVector;
	Rotation = FRotator::ZeroRotator;
	return false;
}

FRotator UGKitCameraBlueprintLibrary::GetCameraViewRotation(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetCameraViewRotation();
	return FRotator::ZeroRotator;
}

bool UGKitCameraBlueprintLibrary::GetCameraLookRotation(UObject* Context, FRotator& Rotation, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetCameraLookRotation(Rotation);
	Rotation = FRotator::ZeroRotator;
	return false;
}

FRotator UGKitCameraBlueprintLibrary::GetControllerLookRotation(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		if (AController* Controller = Director->GetOwningController()) return Controller->GetControlRotation();
	return FRotator::ZeroRotator;
}

bool UGKitCameraBlueprintLibrary::SetActiveCameraAnchor(UObject* Context, const FGKitCameraTarget& Target,
	const bool bSnap, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetActiveCameraAnchor(Target, bSnap);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetActiveCameraAimTarget(UObject* Context, const FGKitCameraTarget& Target,
	const bool bSnap, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetActiveCameraAimTarget(Target, bSnap);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetActiveScreenPosition(UObject* Context, const FVector2D NormalizedUV, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetActiveScreenPosition(NormalizedUV);
	return false;
}

int64 UGKitCameraBlueprintLibrary::BeginExternalCameraControl(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->BeginExternalCameraControl();
	return 0;
}

bool UGKitCameraBlueprintLibrary::EndExternalCameraControl(UObject* Context, const int64 Token, APlayerController* PC, const EGKitCameraReturnMode ReturnMode)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->EndExternalCameraControl(Token, ReturnMode);
	return false;
}

FGuid UGKitCameraBlueprintLibrary::PlayCinematicCue(UObject* Context, UGKitCinematicCueComponent* Cue, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->PlayCinematicCue(Cue);
	return FGuid();
}

bool UGKitCameraBlueprintLibrary::StopCinematic(UObject* Context, const FGuid SessionHandle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->StopCinematic(SessionHandle);
	return false;
}

bool UGKitCameraBlueprintLibrary::SkipCinematic(UObject* Context, const FGuid SessionHandle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SkipCinematic(SessionHandle);
	return false;
}

bool UGKitCameraBlueprintLibrary::IsCameraReady(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->IsCameraReady();
	return false;
}

FVector UGKitCameraBlueprintLibrary::GetCameraRelativeMovementInputVector(UObject* Context,
	const float ForwardInput, const float RightInput, APlayerController* PC)
{
	FVector Location;
	FRotator Rotation;
	if (!GetFinalPlayerViewpoint(Context, Location, Rotation, PC)) return FVector::ZeroVector;
	const FRotationMatrix Basis(FRotator(0.0f, Rotation.Yaw, 0.0f));
	return Basis.GetUnitAxis(EAxis::X) * ForwardInput + Basis.GetUnitAxis(EAxis::Y) * RightInput;
}
