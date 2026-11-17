#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Camera/GKitCameraTypes.h"
#include "GKitCameraBlueprintLibrary.generated.h"

class ALevelSequenceActor;
class APlayerController;
class AGKitTargetCameraActor;
class UCameraComponent;
class UGKitCameraDirectorComponent;

/** World-context shortcuts that resolve a local controller only when that context is unambiguous. */
UCLASS()
class GAMEKITFRAMEWORK_API UGKitCameraBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Sets a camera using DefaultViewTransition on the resolved player's Camera Manager. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Scene", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetSceneCamera(UObject* WorldContextObject, UCameraComponent* Camera,
		APlayerController* PlayerController = nullptr);

	/** Advanced variant for a one-off transition override. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Scene", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetSceneCameraWithTransition(UObject* WorldContextObject, UCameraComponent* Camera,
		const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Follow", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool FollowActor(UObject* WorldContextObject, AActor* TargetActor,
		const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Orbit", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetOrbitCamera(UObject* WorldContextObject, AActor* TargetActor, AGKitTargetCameraActor* AuthoredCamera = nullptr,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Orbit", meta=(WorldContext="WorldContextObject", AdvancedDisplay="AuthoredCamera,PlayerController"))
	static bool SetOrbitCameraWithTransition(UObject* WorldContextObject, AActor* TargetActor,
		AGKitTargetCameraActor* AuthoredCamera, const FViewTargetTransitionParams& Transition,
		APlayerController* PlayerController = nullptr);

	/** Creates a temporary copy of the active Follow/Orbit rig and targets it at the Actor. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Focus", meta=(WorldContext="WorldContextObject", DisplayName="Move Camera Rig To Actor", AdvancedDisplay="PlayerController"))
	static bool MoveCameraRigToActor(UObject* WorldContextObject, AActor* TargetActor, float ZoomDistance,
		const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy,
		FGuid& OutTemporaryCameraGuid, APlayerController* PlayerController = nullptr);

	/** Creates a temporary copy of the active Follow/Orbit rig and places its pivot at the location. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Focus", meta=(WorldContext="WorldContextObject", DisplayName="Move Camera Rig To Location", AdvancedDisplay="PlayerController"))
	static bool MoveCameraRigToLocation(UObject* WorldContextObject, FVector WorldLocation, float ZoomDistance,
		const FViewTargetTransitionParams& Transition, const FGKitTemporaryCameraPolicy& Policy,
		FGuid& OutTemporaryCameraGuid, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Focus", meta=(WorldContext="WorldContextObject", DisplayName="Restore Camera Target", AdvancedDisplay="PlayerController"))
	static bool RestoreCameraTarget(UObject* WorldContextObject, FGuid TemporaryCameraGuid,
		const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool PlayCinematic(UObject* WorldContextObject, ALevelSequenceActor* SequenceActor,
		const FGKitCinematicInputPolicy& InputPolicy, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool StopCinematic(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SkipCinematic(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

private:
	static UGKitCameraDirectorComponent* ResolveDirector(UObject* WorldContextObject, APlayerController* ExplicitController);
};
