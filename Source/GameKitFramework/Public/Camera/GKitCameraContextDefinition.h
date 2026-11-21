#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Camera/PlayerCameraManager.h"
#include "GKitCameraContextDefinition.generated.h"

class AActor;

UENUM(BlueprintType)
enum class EGKitCameraRigInitialization : uint8
{
	UseExplicitElseFallback,
	AlwaysCreateNew
};

UENUM(BlueprintType)
enum class EGKitCameraFallbackPolicy : uint8
{
	CreateNewRig,
	UseActorFallbackView
};

/** One authored source-selection context. Its object reference is its runtime identity. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitCameraContextDefinition : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Rig Initialization", ToolTip="Use Explicit Else Fallback accepts a source supplied by the request and uses the selected fallback if none is supplied. Always Create New ignores explicit sources and spawns a new Default Rig."))
	EGKitCameraRigInitialization RigInitialization = EGKitCameraRigInitialization::UseExplicitElseFallback;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback", EditConditionHides, DisplayName="Fallback", ToolTip="Used only by Use Explicit Else Fallback when the request contains no explicit source or camera."))
	EGKitCameraFallbackPolicy Fallback = EGKitCameraFallbackPolicy::CreateNewRig;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew || (RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback && Fallback == EGKitCameraFallbackPolicy::CreateNewRig)", EditConditionHides, DisplayName="Default Rig Class", ToolTip="Rig class created by Always Create New or by the Create New Rig fallback."))
	TSubclassOf<AActor> DefaultRigClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(GetOptions="GetAvailableModeOptions", EditCondition="RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew || (RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback && Fallback == EGKitCameraFallbackPolicy::CreateNewRig)", EditConditionHides, DisplayName="Default Mode", ToolTip="Mode applied when this Context selects a rig. Choose Default to use the rig Operator's required Default Mode, or choose a mode authored on that rig."))
	FName InitialMode = TEXT("Default");

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew || (RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback && Fallback == EGKitCameraFallbackPolicy::CreateNewRig)", EditConditionHides, DisplayName="Match Pawn Forward on Spawn", ToolTip="When a new rig is spawned for a Pawn, its world yaw starts from the Pawn's forward direction. Disable this for fixed views such as isometric cameras."))
	bool bMatchPawnForwardOnSpawn = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="RigInitialization == EGKitCameraRigInitialization::AlwaysCreateNew || (RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback && Fallback == EGKitCameraFallbackPolicy::CreateNewRig)", EditConditionHides, DisplayName="Initial Camera Rotation", Units="deg", ToolTip="Relative rotation offset added to the Pawn rotation when Match Pawn Forward on Spawn is enabled; otherwise this is the rig's world spawn rotation."))
	FRotator InitialCameraRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="RigInitialization == EGKitCameraRigInitialization::UseExplicitElseFallback", EditConditionHides, DisplayName="Reuse Matching Rig", ToolTip="Allows reuse of a live rig with the same rig class, target Actor, and target component across Contexts that also allow reuse. Idle rigs are removed using the limits in Camera Configuration. Always Create New always spawns a new Actor."))
	bool bReuseRig = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Use Default Context on Possess", ToolTip="For a Pawn-linked camera view, a possession change selects this Camera Configuration's Default Context for the new Pawn so its CameraSync overrides apply. Turn this off for a Context that must remain active while possession changes."))
	bool bFollowPossession = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(DisplayName="Override Director Blend", ToolTip="When enabled, these values are used when activating this Context. When disabled, the Director's Default Blend is used. A transition override supplied by the request takes precedence."))
	bool bOverrideTransition = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="bOverrideTransition", EditConditionHides, DisplayName="Blend Time", ToolTip="Duration of the ViewTarget transition when this Context is activated.", ClampMin="0.0", Units="s"))
	float BlendTime = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="bOverrideTransition", EditConditionHides, DisplayName="Blend Function", ToolTip="Easing curve used by the ViewTarget transition."))
	TEnumAsByte<EViewTargetBlendFunction> BlendFunction = VTBlend_Cubic;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="bOverrideTransition", EditConditionHides, DisplayName="Blend Exponent", ToolTip="Exponent used by the blend function when applicable.", ClampMin="0.0"))
	float BlendExponent = 2.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(EditCondition="bOverrideTransition", EditConditionHides, DisplayName="Lock Outgoing", ToolTip="Keeps the outgoing ViewTarget fixed during the blend."))
	bool bLockOutgoing = false;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Context")
	TArray<FString> GetAvailableModeOptions() const;

	static TArray<FName> GetAvailableModesForRigClass(TSubclassOf<AActor> RigClass);

	FViewTargetTransitionParams MakeTransition() const;
};
