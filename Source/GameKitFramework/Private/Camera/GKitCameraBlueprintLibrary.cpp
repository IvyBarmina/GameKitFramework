#include "Camera/GKitCameraBlueprintLibrary.h"

#include "Camera/GKitCameraDirector.h"
#include "Camera/GKitTargetCameraActor.h"
#include "Components/ActorComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Math/RotationMatrix.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraBlueprintLibrary, Log, All);

namespace
{
	APlayerController* GetLocalControllerFromActor(AActor* Actor)
	{
		for (int32 Depth = 0; IsValid(Actor) && Depth < 8; ++Depth)
		{
			if (APlayerController* Controller = Cast<APlayerController>(Actor); Controller && Controller->IsLocalController()) return Controller;
			if (APawn* Pawn = Cast<APawn>(Actor))
			{
				if (APlayerController* Controller = Cast<APlayerController>(Pawn->GetController()); Controller && Controller->IsLocalController()) return Controller;
			}
			if (APlayerController* InstigatorController = Cast<APlayerController>(Actor->GetInstigatorController()); InstigatorController && InstigatorController->IsLocalController()) return InstigatorController;
			Actor = Actor->GetOwner();
		}
		return nullptr;
	}
}

APlayerCameraManager* UGKitCameraBlueprintLibrary::GetPlayerCameraManagerForController(AController* Controller)
{
	const APlayerController* PlayerController = Cast<APlayerController>(Controller);
	return IsValid(PlayerController) ? PlayerController->PlayerCameraManager : nullptr;
}

AGKitCameraDirector* UGKitCameraBlueprintLibrary::ResolveDirector(UObject* WorldContextObject, APlayerController* ExplicitController)
{
	if (ExplicitController)
	{
		if (!ExplicitController->IsLocalController()) return nullptr;
		return Cast<AGKitCameraDirector>(ExplicitController->PlayerCameraManager);
	}
	if (!WorldContextObject || !GEngine) return nullptr;
	UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
	if (!World) return nullptr;

	APlayerController* ResolvedController = GetLocalControllerFromActor(Cast<AActor>(WorldContextObject));
	if (!ResolvedController)
	{
		if (const UActorComponent* Component = Cast<UActorComponent>(WorldContextObject))
		{
			ResolvedController = GetLocalControllerFromActor(Component->GetOwner());
		}
	}
	if (ResolvedController && ResolvedController->GetWorld() == World)
	{
		return Cast<AGKitCameraDirector>(ResolvedController->PlayerCameraManager);
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	const TArray<ULocalPlayer*> LocalPlayers = GameInstance ? GameInstance->GetLocalPlayers() : TArray<ULocalPlayer*>();
	if (LocalPlayers.Num() == 1 && IsValid(LocalPlayers[0]))
	{
		APlayerController* Controller = LocalPlayers[0]->GetPlayerController(World);
		if (Controller && Controller->IsLocalController()) return Cast<AGKitCameraDirector>(Controller->PlayerCameraManager);
	}
	UE_LOG(LogGKitCameraBlueprintLibrary, Warning,
		TEXT("Camera request was rejected: no unambiguous local PlayerController for context '%s' (LocalPlayers=%d). Pass a LocalPlayerController explicitly."),
		*GetNameSafe(WorldContextObject), LocalPlayers.Num());
	return nullptr;
}

bool UGKitCameraBlueprintLibrary::SetSceneCamera(UObject* Context, UCameraComponent* Camera, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetSceneCamera(Camera);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetSceneCameraWithTransition(UObject* Context, UCameraComponent* Camera, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetSceneCameraWithTransition(Camera, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::FollowActor(UObject* Context, AActor* TargetActor, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->FollowActor(TargetActor, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetOrbitCamera(UObject* Context, AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetOrbitCamera(TargetActor, AuthoredCamera);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetOrbitCameraWithTransition(UObject* Context, AActor* TargetActor,
	AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetOrbitCameraWithTransition(TargetActor, AuthoredCamera, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::RequestCameraActor(UObject* Context, AActor* CameraActor,
	const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestCameraActor(CameraActor, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::RequestCameraRig(UObject* Context, TSubclassOf<AGKitTargetCameraActor> CameraRigClass,
	AActor* TargetActor, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestCameraRig(CameraRigClass, TargetActor, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetActiveCameraProfile(UObject* Context, const FName ProfileId,
	const float BlendTime, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SetActiveCameraProfile(ProfileId, BlendTime);
	return false;
}

FName UGKitCameraBlueprintLibrary::GetActiveCameraProfile(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetActiveCameraProfile();
	return NAME_None;
}

FGuid UGKitCameraBlueprintLibrary::RequestCameraContext(UObject* Context, UGKitCameraContextDefinition* CameraContext,
	const FGKitCameraContextRequestParams& Params, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RequestCameraContext(CameraContext, Params);
	return FGuid();
}

bool UGKitCameraBlueprintLibrary::ReleaseCameraRequest(UObject* Context, const FGuid Handle, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->ReleaseCameraRequest(Handle);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetActiveCameraMode(UObject* Context, const FName ModeId,
	const float BlendSeconds, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SetActiveCameraMode(ModeId, BlendSeconds);
	return false;
}

UGKitCameraContextDefinition* UGKitCameraBlueprintLibrary::GetActiveCameraContext(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetActiveCameraContext();
	return nullptr;
}

bool UGKitCameraBlueprintLibrary::ActivateThirdPersonCamera(UObject* Context,
	TSubclassOf<AGKitThirdPersonCameraActor> ThirdPersonRigClass, AActor* TargetActor,
	const FViewTargetTransitionParams& Transition, USceneComponent* TargetPivotComponent, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->ActivateThirdPersonCamera(ThirdPersonRigClass, TargetActor, Transition, TargetPivotComponent);
	return false;
}

bool UGKitCameraBlueprintLibrary::SwitchThirdPersonPerspective(UObject* Context, const bool bThirdPerson,
	TSubclassOf<AGKitTargetCameraActor> RigClass, UCameraComponent* FirstPersonCamera,
	const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SwitchThirdPersonPerspective(bThirdPerson, RigClass, FirstPersonCamera, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetThirdPersonStance(UObject* Context, const EGKitThirdPersonStance Stance,
	const float BlendSpeed, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
		return Director->SetThirdPersonStance(Stance, BlendSpeed);
	return false;
}

FVector UGKitCameraBlueprintLibrary::GetCameraRelativeMovementInputVector(UObject* Context,
	const float ForwardInput, const float RightInput, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC))
	{
		FVector Forward;
		FVector Right;
		if (Director->GetCameraRelativeMovementBasis(Forward, Right))
		{
			return Forward * ForwardInput + Right * RightInput;
		}
	}

	APlayerController* Controller = PC;
	if (!Controller && IsValid(Context) && Context->GetWorld())
	{
		Controller = Context->GetWorld()->GetFirstPlayerController();
	}
	if (!Controller)
	{
		return FVector::ZeroVector;
	}

	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	const FRotationMatrix YawMatrix(YawRotation);
	return YawMatrix.GetUnitAxis(EAxis::X) * ForwardInput + YawMatrix.GetUnitAxis(EAxis::Y) * RightInput;
}

UCameraComponent* UGKitCameraBlueprintLibrary::GetActiveCameraComponent(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetActiveCameraComponent();
	return nullptr;
}

bool UGKitCameraBlueprintLibrary::GetPlayerViewpoint(UObject* Context, FVector& Location, FRotator& Rotation, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->GetPlayerViewpoint(Location, Rotation);
	Location = FVector::ZeroVector;
	Rotation = FRotator::ZeroRotator;
	return false;
}

bool UGKitCameraBlueprintLibrary::MoveCameraRigToActor(UObject* Context, AActor* TargetActor, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid, APlayerController* PC)
{
	OutGuid.Invalidate();
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->MoveCameraRigToActor(TargetActor, ZoomDistance, Transition, Policy, OutGuid);
	return false;
}

bool UGKitCameraBlueprintLibrary::MoveCameraRigToLocation(UObject* Context, const FVector WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid, APlayerController* PC)
{
	OutGuid.Invalidate();
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->MoveCameraRigToLocation(WorldLocation, ZoomDistance, Transition, Policy, OutGuid);
	return false;
}

bool UGKitCameraBlueprintLibrary::RestoreCameraTarget(UObject* Context, const FGuid Guid, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->RestoreCameraTarget(Guid, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::PlayCinematic(UObject* Context, ALevelSequenceActor* SequenceActor, const FGKitCinematicInputPolicy& Policy, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->PlayCinematic(SequenceActor, Policy);
	return false;
}

bool UGKitCameraBlueprintLibrary::StopCinematic(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->StopCinematic();
	return false;
}

bool UGKitCameraBlueprintLibrary::SkipCinematic(UObject* Context, APlayerController* PC)
{
	if (AGKitCameraDirector* Director = ResolveDirector(Context, PC)) return Director->SkipCinematic();
	return false;
}
