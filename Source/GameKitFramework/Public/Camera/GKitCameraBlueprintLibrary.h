#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Camera/GKitCameraDirector.h"
#include "GKitCameraBlueprintLibrary.generated.h"

class AController;
class APlayerCameraManager;
class APlayerController;
class APawn;

/** Blueprint facade for the local player's single Camera Director and request stack. */
UCLASS()
class GAMEKITFRAMEWORK_API UGKitCameraBlueprintLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	static APlayerCameraManager* GetPlayerCameraManagerForController(AController* Controller);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Activation,Transition", AdvancedDisplay="PlayerController"))
	static FGuid UseCamera(UObject* WorldContextObject, AActor* Source, UCameraComponent* Camera,
		const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Activation,Transition", AdvancedDisplay="PlayerController", DisplayName="Create & Activate Camera Rig", ToolTip="Spawn the selected Rig Class (or Default Cinematic Rig Class when omitted) at the possessed Pawn's world location, or world origin without a Pawn, using identity world rotation. Initialize the Operator from the current Pawn/Controller and the rig's authored Anchor and Initial Camera Orientation, apply Activation, and submit an active Director request. The Anchor and continuous Camera Orientation Source may subsequently move or rotate the camera. Transition may change ViewTarget; this does not use Fallback Gameplay Rig Class."))
	static FGuid CreateCamera(UObject* WorldContextObject, TSubclassOf<AActor> RigClass,
		const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", DisplayName="Spawn Simple Camera (Inactive)", ToolTip="Spawn a Simple CameraActor at this absolute world camera transform. Returns an inactive Camera Handle and does not change ViewTarget; call Blend To Camera to activate it."))
	static FGuid CreateCameraAtTransform(UObject* WorldContextObject, FTransform WorldCameraTransform,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", DisplayName="Spawn Camera Rig (Inactive)", ToolTip="Spawn the explicit Rig Class, or Default Cinematic Rig Class when omitted, at Initial Transform. Returns an inactive Camera Handle and does not change ViewTarget; call Blend To Camera to activate it. Never uses Fallback Gameplay Rig Class."))
	static FGuid CreateCameraFromRig(UObject* WorldContextObject, TSubclassOf<AActor> RigClass,
		FTransform InitialTransform, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", DisplayName="Spawn Default Cinematic Rig (Inactive)", ToolTip="Spawn Default Cinematic Rig Class at Initial Transform and return an inactive Camera Handle. This does not change ViewTarget; call Blend To Camera to activate it."))
	static FGuid CreateDefaultCinematicCamera(UObject* WorldContextObject, FTransform InitialTransform,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Transition", AdvancedDisplay="PlayerController", DisplayName="Blend To Camera", ToolTip="Activate or re-activate a previously spawned inactive Camera Handle on the existing request stack, using this ViewTarget transition. Does not spawn a camera."))
	static bool BlendToCamera(UObject* WorldContextObject, FGuid CameraHandle,
		const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Target", AdvancedDisplay="bSnap,PlayerController", DisplayName="Set Camera Anchor", ToolTip="Set or clear the Anchor on this created GKit rig. A Simple CameraActor has no Anchor."))
	static bool SetCreatedCameraAnchor(UObject* WorldContextObject, FGuid CameraHandle,
		const FGKitCameraTarget& Target, bool bSnap = false, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Target", AdvancedDisplay="bSnap,PlayerController", DisplayName="Set Camera Aim Target", ToolTip="Set the Aim Target on a created rig, or point a Simple CameraActor at the target's current position."))
	static bool SetCreatedCameraAimTarget(UObject* WorldContextObject, FGuid CameraHandle,
		const FGKitCameraTarget& Target, bool bSnap = false, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", DisplayName="Set Camera Screen Position", ToolTip="Set Composer framing for this created GKit rig. A Simple CameraActor has no Composer."))
	static bool SetCreatedCameraScreenPosition(UObject* WorldContextObject, FGuid CameraHandle,
		FVector2D NormalizedUV, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static AActor* GetCreatedCameraSource(UObject* WorldContextObject, FGuid CameraHandle,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Create", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static UGKitCameraOperatorComponent* GetCreatedCameraOperator(UObject* WorldContextObject, FGuid CameraHandle,
		APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Activation,Transition", AdvancedDisplay="PlayerController"))
	static FGuid RequestPawnView(UObject* WorldContextObject, APawn* Pawn,
		const FGKitCameraActivation& Activation, const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Transition", AdvancedDisplay="PlayerController", DisplayName="Temporal View To Target", ToolTip="Target accepts either an Actor or Scene Component. The active rig is reused when safe; Release Camera restores the underlying request's target."))
	static FGuid RequestTemporaryViewToTarget(UObject* WorldContextObject, UPARAM(DisplayName="Target (Actor or Component)") UObject* Target,
		const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Transition", AdvancedDisplay="PlayerController", DisplayName="Temporal View To Transform", ToolTip="The world transform is a tracking target, not the camera's absolute world transform."))
	static FGuid RequestTemporaryViewToTransform(UObject* WorldContextObject, FTransform WorldTransform,
		const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Transition", AdvancedDisplay="PlayerController"))
	static bool ReleaseCamera(UObject* WorldContextObject, FGuid Handle, const FGKitCameraTransition& Transition, APlayerController* PlayerController = nullptr, EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(WorldContext="WorldContextObject", AutoCreateRefTerm="Options", AdvancedDisplay="PlayerController", ToolTip="Submit one short camera shot to the existing Director request stack and return its handle."))
	static FGuid PlayCameraShot(UObject* WorldContextObject, const FGKitCameraShotOptions& Options, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Shot", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Stop the specified shot handle and apply its authored Exit Transition and Return Mode."))
	static bool StopCameraShot(UObject* WorldContextObject, FGuid Handle, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool IsCameraRequestRegistered(UObject* WorldContextObject, FGuid Handle, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Request", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool IsCameraTransitionComplete(UObject* WorldContextObject, FGuid Handle, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static UGKitCameraOperatorComponent* GetActiveOperator(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static AActor* GetActiveCameraSource(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool GetFinalPlayerViewpoint(UObject* WorldContextObject, FVector& Location, FRotator& Rotation, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Return the actual rendered camera rotation, including the current Director blend or Sequencer Camera Cut."))
	static FRotator GetCameraViewRotation(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Return the active GKit rig's logical look rotation. This is separate from Controller Control Rotation and the final rendered view."))
	static bool GetCameraLookRotation(UObject* WorldContextObject, FRotator& Rotation, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Return the local PlayerController Control Rotation, separate from the rig's logical look and final rendered view."))
	static FRotator GetControllerLookRotation(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Target", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetActiveCameraAnchor(UObject* WorldContextObject, const FGKitCameraTarget& Target, bool bSnap = false, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Target", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetActiveCameraAimTarget(UObject* WorldContextObject, const FGKitCameraTarget& Target, bool bSnap = false, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Composition", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool SetActiveScreenPosition(UObject* WorldContextObject, FVector2D NormalizedUV, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|External", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static int64 BeginExternalCameraControl(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|External", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool EndExternalCameraControl(UObject* WorldContextObject, int64 Token, APlayerController* PlayerController = nullptr, EGKitCameraReturnMode ReturnMode = EGKitCameraReturnMode::Resume);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Play one Cinematic Cue as the Director's active session and return its session handle."))
	static FGuid PlayCinematicCue(UObject* WorldContextObject, UGKitCinematicCueComponent* Cue, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Cancel the specified cinematic session. This does not skip to the end or commit gameplay outcome."))
	static bool StopCinematic(UObject* WorldContextObject, FGuid SessionHandle, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Cinematic", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController", ToolTip="Skip the specified session only when its Cue allows skipping; the Sequence goes to its visual end state."))
	static bool SkipCinematic(UObject* WorldContextObject, FGuid SessionHandle, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Alignment", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static bool IsCameraReady(UObject* WorldContextObject, APlayerController* PlayerController = nullptr);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Movement", meta=(WorldContext="WorldContextObject", AdvancedDisplay="PlayerController"))
	static FVector GetCameraRelativeMovementInputVector(UObject* WorldContextObject, float ForwardInput, float RightInput, APlayerController* PlayerController = nullptr);

private:
	static AGKitCameraDirector* ResolveDirector(UObject* WorldContextObject, APlayerController* ExplicitController);
};
