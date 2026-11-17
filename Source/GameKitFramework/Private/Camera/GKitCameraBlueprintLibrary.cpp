#include "Camera/GKitCameraBlueprintLibrary.h"

#include "Camera/GKitCameraDirectorComponent.h"
#include "Components/ActorComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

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

UGKitCameraDirectorComponent* UGKitCameraBlueprintLibrary::ResolveDirector(UObject* WorldContextObject, APlayerController* ExplicitController)
{
	if (ExplicitController)
	{
		if (!ExplicitController->IsLocalController()) return nullptr;
		return ExplicitController->FindComponentByClass<UGKitCameraDirectorComponent>();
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
		return ResolvedController->FindComponentByClass<UGKitCameraDirectorComponent>();
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	const TArray<ULocalPlayer*> LocalPlayers = GameInstance ? GameInstance->GetLocalPlayers() : TArray<ULocalPlayer*>();
	if (LocalPlayers.Num() == 1 && IsValid(LocalPlayers[0]))
	{
		APlayerController* Controller = LocalPlayers[0]->GetPlayerController(World);
		if (Controller && Controller->IsLocalController()) return Controller->FindComponentByClass<UGKitCameraDirectorComponent>();
	}
	UE_LOG(LogGKitCameraBlueprintLibrary, Warning,
		TEXT("Camera request was rejected: no unambiguous local PlayerController for context '%s' (LocalPlayers=%d). Pass a LocalPlayerController explicitly."),
		*GetNameSafe(WorldContextObject), LocalPlayers.Num());
	return nullptr;
}

bool UGKitCameraBlueprintLibrary::SetSceneCamera(UObject* Context, UCameraComponent* Camera, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->SetSceneCamera(Camera);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetSceneCameraWithTransition(UObject* Context, UCameraComponent* Camera, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->SetSceneCameraWithTransition(Camera, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::FollowActor(UObject* Context, AActor* TargetActor, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->FollowActor(TargetActor, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetOrbitCamera(UObject* Context, AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->SetOrbitCamera(TargetActor, AuthoredCamera);
	return false;
}

bool UGKitCameraBlueprintLibrary::SetOrbitCameraWithTransition(UObject* Context, AActor* TargetActor,
	AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->SetOrbitCameraWithTransition(TargetActor, AuthoredCamera, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::MoveCameraRigToActor(UObject* Context, AActor* TargetActor, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid, APlayerController* PC)
{
	OutGuid.Invalidate();
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->MoveCameraRigToActor(TargetActor, ZoomDistance, Transition, Policy, OutGuid);
	return false;
}

bool UGKitCameraBlueprintLibrary::MoveCameraRigToLocation(UObject* Context, const FVector WorldLocation, const float ZoomDistance,
	const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy, FGuid& OutGuid, APlayerController* PC)
{
	OutGuid.Invalidate();
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->MoveCameraRigToLocation(WorldLocation, ZoomDistance, Transition, Policy, OutGuid);
	return false;
}

bool UGKitCameraBlueprintLibrary::RestoreCameraTarget(UObject* Context, const FGuid Guid, const FViewTargetTransitionParams& Transition, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->RestoreCameraTarget(Guid, Transition);
	return false;
}

bool UGKitCameraBlueprintLibrary::PlayCinematic(UObject* Context, ALevelSequenceActor* SequenceActor, const FGKitCinematicInputPolicy& Policy, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->PlayCinematic(SequenceActor, Policy);
	return false;
}

bool UGKitCameraBlueprintLibrary::StopCinematic(UObject* Context, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->StopCinematic();
	return false;
}

bool UGKitCameraBlueprintLibrary::SkipCinematic(UObject* Context, APlayerController* PC)
{
	if (UGKitCameraDirectorComponent* Director = ResolveDirector(Context, PC)) return Director->SkipCinematic();
	return false;
}
