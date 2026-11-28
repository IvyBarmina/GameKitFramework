#pragma once

#include "CoreMinimal.h"
#include "Application/Composition/GKitApplicationSubsystem.h"
#include "Components/ActorComponent.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "GKitInputRouterComponent.generated.h"

class UEnhancedInputLocalPlayerSubsystem;
class UEnhancedInputComponent;
class UInputAction;
class UInputComponent;
class UGKitInputProfile;
class UGKitUIFlowSubsystem;
class UInputMappingContext;
class ULocalPlayer;
class APlayerController;
class APawn;
class UGKitCameraOperatorComponent;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInputAvailabilityChangedSignature, bool, bAvailable);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitCinematicSkipInputRequestedSignature);

UENUM(BlueprintType)
enum class EGKitInputReceiverKind : uint8
{
	Controller UMETA(DisplayName="Player Controller", ToolTip="Send Look to the local PlayerController through AddYawInput/AddPitchInput. Zoom is not implemented by the Controller route."),
	CurrentPawn UMETA(DisplayName="Current Pawn", ToolTip="Resolve the local PlayerController's currently possessed Pawn for each input event and call its GKit Input Receiver interface."),
	ExplicitReceiver UMETA(DisplayName="Explicit Receiver", ToolTip="Send input to the selected UObject, Actor or Actor Component implementing GKit Input Receiver. A missing receiver blocks this event without fallback."),
	ActiveGKitRig UMETA(DisplayName="Active GKit Rig", ToolTip="Resolve the active GKit Camera Operator from the local PlayerController's current GKit Camera Director for each event. No fallback is used during external camera control or when a simple camera is active."),
	None UMETA(DisplayName="None", ToolTip="Ignore this input channel.")
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitInputReceiverTarget
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input Receiver", meta=(ToolTip="Select the explicit input destination. Look and Zoom have independent defaults and overrides."))
	EGKitInputReceiverKind Kind = EGKitInputReceiverKind::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Input Receiver", meta=(EditCondition="Kind == EGKitInputReceiverKind::ExplicitReceiver", EditConditionHides, ToolTip="UObject, Actor or Actor Component implementing GKit Input Receiver. Runtime route overrides retain only a weak reference."))
	TObjectPtr<UObject> ExplicitReceiver = nullptr;
};

/** Applies the active GKit profile and the existing Application/UIFlow policies to one local player. */
UCLASS(BlueprintType, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitInputRouterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitInputRouterComponent();

	/** Re-evaluates Application Phase, UI Flow policy, profile and explicitly requested input modes. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input", meta=(ToolTip="Re-read the existing Input Profile and reconcile the current Application Phase, UI Flow policy and explicitly requested modes with their existing Mapping Contexts. It does not create or select Input Actions."))
	void RefreshInputRouting();

	/** Enables the profile's Inspect context and suppresses Gameplay context while Inspect is active. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Modes", meta=(ToolTip="Enable or disable the existing profile's Inspect input context and Inspect routing. This does not change camera ViewTarget or create an Input Mapping Context."))
	void SetInspectInputEnabled(bool bEnabled);

	/** Replaces one owner's independent Camera, Gameplay and Interaction input blocks. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy", meta=(ToolTip="Replace the blocks owned by Policy Owner for Camera, Gameplay and Interaction independently. A true block suppresses that input family until this owner is cleared or updated; Camera blocking does not itself block movement."))
	void SetInputPolicy(FGuid PolicyOwner, bool bBlockCamera, bool bBlockGameplay, bool bBlockInteraction);
	/** Removes every input block owned by this token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy", meta=(ToolTip="Remove every input block owned by this Policy Owner. Required token must match the owner that set the policy; unrelated owners remain unchanged."))
	void ClearInputPolicy(FGuid PolicyOwner);
	/** Adds/removes the optional Cinematic Skip mapping for one explicit owner token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy", meta=(ToolTip="Enable or remove automatic routing of the existing Input Profile Skip Action for this session token. This does not change whether the Cinematic itself allows Skip."))
	void SetCinematicInputEnabled(FGuid SessionOwner, bool bEnabled);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Input|Camera", meta=(ToolTip="Default Look recipient when no live owner-scoped Look override is active. ViewTarget changes never alter this route."))
	FGKitInputReceiverTarget DefaultLookReceiver;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Input|Camera", meta=(ToolTip="Default Zoom recipient when no live owner-scoped Zoom override is active. Defaults to None."))
	FGKitInputReceiverTarget DefaultZoomReceiver;

	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target", ToolTip="Required receiver target. Replaces the persistent default Look destination; it remains until another default is assigned. This does not change ViewTarget."))
	bool SetDefaultLookReceiver(const FGKitInputReceiverTarget& Target);

	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target", ToolTip="Required receiver target. Replaces the persistent default Zoom destination; it remains until another default is assigned. This does not change ViewTarget."))
	bool SetDefaultZoomReceiver(const FGKitInputReceiverTarget& Target);

	/** Push one owner-scoped Look route. The returned token can be released in any order. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target", ToolTip="Required Scope Owner and receiver Target. Temporarily overrides only Look until this route token is released, the Scope Owner Actor ends play, or the explicit receiver's Actor ends play; it never changes camera requests or ViewTarget."))
	FGuid PushLookReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target);

	/** Push one owner-scoped Zoom route. The returned token can be released in any order. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target", ToolTip="Required Scope Owner and receiver Target. Temporarily overrides only Zoom until this route token is released, the Scope Owner Actor ends play, or the explicit receiver's Actor ends play; it never changes camera requests or ViewTarget."))
	FGuid PushZoomReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target);

	/** Push Look and Zoom to one explicit Operator with one atomic owner token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(ToolTip="Required Scope Owner and existing Camera Operator implementing GKit Input Receiver. Temporarily routes both Look and Zoom to this Operator; release the returned token after the interactive view. Actor-owned routes are also released at the owner's EndPlay or when the receiver's Actor ends play. This does not activate a camera."))
	FGuid PushCameraControl(UObject* ScopeOwner, UGKitCameraOperatorComponent* Operator);

	/** Release only the route override represented by this token. Releasing twice is safe. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(ToolTip="Required route token returned by a Push route operation. Removes only that temporary Look/Zoom override; other owners and defaults remain unchanged. Repeating the call is safe."))
	bool ReleaseInputRoute(FGuid RouteHandle);

	UFUNCTION(BlueprintPure, Category="GKit|Input|Camera", meta=(ToolTip="Return the current highest-priority Look receiver after owner-scoped overrides. None means Look is not routed; this does not select a camera."))
	UObject* GetEffectiveLookReceiver() const;

	UFUNCTION(BlueprintPure, Category="GKit|Input|Camera", meta=(ToolTip="Return the current highest-priority Zoom receiver after owner-scoped overrides. None means Zoom is not routed; this does not select a camera."))
	UObject* GetEffectiveZoomReceiver() const;

	/** Owner-scoped temporary camera policy. Releasing one owner never clears another system's block. */
	void SetCameraInputBlocked(FGuid PolicyOwner, bool bBlocked);
	void ClearCameraInputPolicy(FGuid PolicyOwner);

	UFUNCTION(BlueprintPure, Category="GKit|Input", meta=(ToolTip="Report whether Gameplay input such as movement is currently available after Application, UIFlow and owner-scoped policies."))
	bool IsGameplayInputAvailable() const { return bGameplayInputAvailable; }

	/** False asks gameplay interaction components to cancel and release active Press/Hold actions. */
	UFUNCTION(BlueprintPure, Category="GKit|Input", meta=(ToolTip="Report whether world Interaction input is available. False also asks interaction components to cancel active Press/Hold actions."))
	bool IsWorldInteractionAvailable() const { return bWorldInteractionAvailable; }

	/** Camera Look/Zoom can remain available in Loading or the active Inspect context while gameplay movement is disabled. UIOnly and owner-scoped camera blocks remain authoritative. */
	UFUNCTION(BlueprintPure, Category="GKit|Input", meta=(ToolTip="Report whether Camera Look/Zoom input is available after phase, Inspect, UIOnly and Camera policy checks. Gameplay movement availability is independent."))
	bool IsCameraInputAvailable() const { return bCameraInputAvailable; }

	UFUNCTION(BlueprintPure, Category="GKit|Input", meta=(ToolTip="Return the active existing GKit Input Profile. None means no profile is currently resolved; this getter does not load or create a profile."))
	UGKitInputProfile* GetActiveInputProfile() const { return ActiveInputProfile; }

	UPROPERTY(BlueprintAssignable, Category="GKit|Input")
	FGKitInputAvailabilityChangedSignature OnGameplayInputAvailabilityChanged;

	UPROPERTY(BlueprintAssignable, Category="GKit|Input")
	FGKitInputAvailabilityChangedSignature OnWorldInteractionAvailabilityChanged;

	/** Raised by the Input Router when an enabled Cinematic Skip Action is pressed. A Blueprint/async coordinator chooses the session. */
	UPROPERTY(BlueprintAssignable, Category="GKit|Input|Cinematic")
	FGKitCinematicSkipInputRequestedSignature OnCinematicSkipInputRequested;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UGKitInputProfile> ActiveInputProfile = nullptr;

	/** Strong references keep only the contexts applied by this component alive until they are removed. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputMappingContext>> ManagedMappingContexts;

	TMap<UInputMappingContext*, int32> ManagedContextPriorities;
	FSoftObjectPath ResolvedProfilePath;
	TWeakObjectPtr<ULocalPlayer> CachedLocalPlayer;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> CachedInputSubsystem;
	TWeakObjectPtr<UEnhancedInputComponent> LoadingConfirmInputComponent;
	TWeakObjectPtr<UInputAction> LoadingConfirmAction;
	TWeakObjectPtr<UInputComponent> CachedInputComponent;
	TWeakObjectPtr<UEnhancedInputComponent> GameplayBackInputComponent;
	TWeakObjectPtr<UInputAction> GameplayBackAction;
	TWeakObjectPtr<UEnhancedInputComponent> CameraInputComponent;
	TWeakObjectPtr<UInputAction> CameraLookAction;
	TWeakObjectPtr<UInputAction> CameraZoomAction;
	TWeakObjectPtr<UInputAction> CameraSkipAction;
	TWeakObjectPtr<UGKitApplicationSubsystem> ApplicationSubsystem;
	TWeakObjectPtr<UGKitUIFlowSubsystem> UIFlowSubsystem;
	uint32 LoadingConfirmBindingHandle = 0;
	uint32 GameplayBackBindingHandle = 0;
	uint32 CameraLookBindingHandle = 0;
	uint32 CameraZoomBindingHandle = 0;
	uint32 CameraSkipBindingHandle = 0;
	bool bHasLoadingConfirmBinding = false;
	bool bHasGameplayBackBinding = false;
	bool bHasCameraLookBinding = false;
	bool bHasCameraZoomBinding = false;
	bool bHasCameraSkipBinding = false;

	bool bInspectInputEnabled = false;
	struct FInputPolicyState
	{
		bool bBlockCamera = false;
		bool bBlockGameplay = false;
		bool bBlockInteraction = false;
		bool IsEmpty() const { return !bBlockCamera && !bBlockGameplay && !bBlockInteraction; }
	};
	TMap<FGuid, FInputPolicyState> InputPolicyOwners;
	TSet<FGuid> CinematicInputOwners;
	TSet<FString> ReportedConfigurationWarnings;
	TWeakObjectPtr<APlayerController> MoveBlockController;
	bool bGameplayInputAvailable = false;
	bool bCameraInputAvailable = false;
	bool bWorldInteractionAvailable = false;
	bool bHasPublishedAvailability = false;
	bool bCapturedControllerInputState = false;
	bool bPreviousShowMouseCursor = false;
	bool bPreviousEnableClickEvents = false;
	bool bPreviousEnableMouseOverEvents = false;
	bool bOwnsMoveIgnoreCount = false;
	struct FRuntimeInputRouteTarget
	{
		EGKitInputReceiverKind Kind = EGKitInputReceiverKind::None;
		TWeakObjectPtr<UObject> ExplicitReceiver;
		bool bExplicitReceiverWasSet = false;
	};
	struct FInputRouteOverride
	{
		FGuid Handle;
		TWeakObjectPtr<UObject> ScopeOwner;
		TWeakObjectPtr<AActor> ScopeOwnerActor;
		bool bHasLook = false;
		bool bHasZoom = false;
		FRuntimeInputRouteTarget Look;
		FRuntimeInputRouteTarget Zoom;
	};
	TArray<FInputRouteOverride> InputRouteOverrides;
	TSet<TWeakObjectPtr<AActor>> InputRouteOwnerActors;
	mutable TSet<FString> ReportedRouteWarnings;

	APlayerController* GetLocalPlayerController() const;
	void BindApplicationSubsystem();
	void BindLocalPlayerSubsystems();
	UGKitInputProfile* ResolveInputProfile();
	void RefreshLoadingConfirmBinding(EGKitApplicationPhase Phase);
	void RemoveLoadingConfirmBinding();
	void RefreshGameplayBackBinding(EGKitApplicationPhase Phase);
	void RemoveGameplayBackBinding();
	void RefreshCameraActionBindings(bool bInspectRoute);
	void RemoveCameraActionBindings();
	void ReconcileMappingContexts(EGKitApplicationPhase Phase, const FGKitUIFlowPolicy& Policy, bool bHasActiveFlowEntry);
	void WarnConfigurationOnce(const FString& Signature, const TCHAR* Message);
	void RemoveManagedMappingContexts();
	void SetAvailability(bool bGameplayAvailable, bool bInteractionAvailable);
	void ApplyCursorVisibility(EGKitApplicationPhase Phase, const FGKitUIFlowPolicy& Policy, bool bHasActiveFlowEntry);
	void RestoreControllerInputState();
	void UpdateOwnedMoveInputBlock(APlayerController* PlayerController, bool bShouldBlock);
	static bool MakeRuntimeRouteTarget(const FGKitInputReceiverTarget& Source, FRuntimeInputRouteTarget& OutTarget);
	FRuntimeInputRouteTarget GetEffectiveLookRoute() const;
	FRuntimeInputRouteTarget GetEffectiveZoomRoute() const;
	FGuid PushRouteOverride(UObject* ScopeOwner, const FGKitInputReceiverTarget* LookTarget,
		const FGKitInputReceiverTarget* ZoomTarget);
	void CompactInputRouteOverrides();
	void RefreshRouteOwnerBindings();
	void DispatchLook(const FVector2D DeltaDegrees);
	void DispatchZoom(float Axis);
	UGKitCameraOperatorComponent* ResolveActiveGKitRig(FName Channel) const;
	void ApplyControllerLook(APlayerController* PlayerController, FVector2D DeltaDegrees) const;
	void WarnRouteOnce(const FString& Signature, const TCHAR* Message) const;

	UFUNCTION()
	void HandleApplicationPhaseChanged(EGKitApplicationPhase Phase);

	UFUNCTION()
	void HandleEffectivePolicyChanged(FGKitUIFlowPolicy Policy, bool bHasActiveFlowEntry);

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleLoadingConfirmAction(const FInputActionValue& Value);
	void HandleGameplayBackAction(const FInputActionValue& Value);
	void HandleCameraLookAction(const FInputActionValue& Value);
	void HandleCameraZoomAction(const FInputActionValue& Value);
	void HandleCinematicSkipAction(const FInputActionValue& Value);
	UFUNCTION() void HandleInputRouteOwnerEndPlay(AActor* Actor, EEndPlayReason::Type Reason);
};
