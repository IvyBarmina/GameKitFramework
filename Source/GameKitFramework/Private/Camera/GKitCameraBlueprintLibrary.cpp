#include "Camera/GKitCameraBlueprintLibrary.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitCameraOperatorComponent.h"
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
}

APlayerCameraManager* UGKitCameraBlueprintLibrary::GetPlayerCameraManagerForController(AController* Controller)
{
	APlayerController* PlayerController = Cast<APlayerController>(Controller);
	return IsValid(PlayerController) ? PlayerController->PlayerCameraManager : nullptr;
}

AGKitCameraDirector* UGKitCameraBlueprintLibrary::ResolveDirector(UObject* WorldContextObject,
	APlayerController* ExplicitController)
{
	if (IsValid(ExplicitController))
	{
		if (!ExplicitController->IsLocalController()) return nullptr;
		return Cast<AGKitCameraDirector>(ExplicitController->PlayerCameraManager);
	}
	if (!WorldContextObject || !GEngine) return nullptr;
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World) return nullptr;
	APlayerController* Controller = ResolveLocalController(Cast<AActor>(WorldContextObject));
	if (!Controller)
	{
		if (const UActorComponent* Component = Cast<UActorComponent>(WorldContextObject))
			Controller = ResolveLocalController(Component->GetOwner());
	}
	if (Controller && Controller->GetWorld() == World) return Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	UGameInstance* GameInstance = World->GetGameInstance();
	const TArray<ULocalPlayer*> Players = GameInstance ? GameInstance->GetLocalPlayers() : TArray<ULocalPlayer*>();
	if (Players.Num() == 1 && IsValid(Players[0]))
	{
		Controller = Players[0]->GetPlayerController(World);
		if (IsValid(Controller) && Controller->IsLocalController()) return Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	}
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
