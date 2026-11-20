#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Camera/GKitCameraTypes.h"
#include "Camera/GKitCameraContextDefinition.h"
#include "Camera/GKitCameraDirector.h"
#include "GKitCameraBlueprintLibrary.generated.h"

class ALevelSequenceActor;
class AController;
class APlayerController;
class APlayerCameraManager;
class AGKitTargetCameraActor;
class AGKitThirdPersonCameraActor;
class UCameraComponent;
class USceneComponent;

/** World-context shortcuts that resolve a local controller only when that context is unambiguous. */
UCLASS()
class GAMEKITFRAMEWORK_API UGKitCameraBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category="GKit|Camera|Source")
	static APlayerCameraManager* GetPlayerCameraManagerForController(AController* Controller);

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

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool RequestCameraActor(UObject* WorldContextObject, AActor* CameraActor,
		const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool RequestCameraRig(UObject* WorldContextObject, TSubclassOf<AGKitTargetCameraActor> CameraRigClass,
		AActor* TargetActor, const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetActiveCameraProfile(UObject* WorldContextObject, FName ProfileId, float BlendTime = 0.35f,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Operator", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static FName GetActiveCameraProfile(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Context", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static FGuid RequestCameraContext(UObject* WorldContextObject, UGKitCameraContextDefinition* Context,
		const FGKitCameraContextRequestParams& Params, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Context", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool ReleaseCameraRequest(UObject* WorldContextObject, FGuid Handle,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Operator", meta=(WorldContext="WorldContextObject", AdvancedDisplay="BlendSeconds,PlayerController"))
	static bool SetActiveCameraMode(UObject* WorldContextObject, FName ModeId, float BlendSeconds = 0.35f,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Context", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static UGKitCameraContextDefinition* GetActiveCameraContext(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Requests", meta=(WorldContext="WorldContextObject", AdvancedDisplay="TargetPivotComponent,PlayerController"))
	static bool ActivateThirdPersonCamera(UObject* WorldContextObject,
		TSubclassOf<AGKitThirdPersonCameraActor> ThirdPersonRigClass, AActor* TargetActor,
		const FViewTargetTransitionParams& Transition, USceneComponent* TargetPivotComponent = nullptr,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Perspective", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SwitchThirdPersonPerspective(UObject* WorldContextObject, bool bThirdPerson,
		TSubclassOf<AGKitTargetCameraActor> ThirdPersonRigClass, UCameraComponent* FirstPersonCamera,
		const FViewTargetTransitionParams& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Perspective", meta=(WorldContext="WorldContextObject", AdvancedDisplay="BlendSpeed,PlayerController"))
	static bool SetThirdPersonStance(UObject* WorldContextObject, EGKitThirdPersonStance Stance,
		float BlendSpeed = -1.0f, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Movement", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static FVector GetCameraRelativeMovementInputVector(UObject* WorldContextObject, float ForwardInput,
		float RightInput, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Source", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static UCameraComponent* GetActiveCameraComponent(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Source", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool GetPlayerViewpoint(UObject* WorldContextObject, FVector& Location, FRotator& Rotation,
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
	static AGKitCameraDirector* ResolveDirector(UObject* WorldContextObject, APlayerController* ExplicitController);
};
