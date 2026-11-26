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
	UFUNCTION(BlueprintCallable, Category="GKit|Input")
	void RefreshInputRouting();

	/** Enables the profile's Inspect context and suppresses Gameplay context while Inspect is active. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Modes")
	void SetInspectInputEnabled(bool bEnabled);

	/** Replaces one owner's independent Camera, Gameplay and Interaction input blocks. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy")
	void SetInputPolicy(FGuid PolicyOwner, bool bBlockCamera, bool bBlockGameplay, bool bBlockInteraction);
	/** Removes every input block owned by this token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy")
	void ClearInputPolicy(FGuid PolicyOwner);
	/** Adds/removes the optional Cinematic Skip mapping for one explicit owner token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Policy")
	void SetCinematicInputEnabled(FGuid SessionOwner, bool bEnabled);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Input|Camera", meta=(ToolTip="Default Look recipient when no live owner-scoped Look override is active. ViewTarget changes never alter this route."))
	FGKitInputReceiverTarget DefaultLookReceiver;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Input|Camera", meta=(ToolTip="Default Zoom recipient when no live owner-scoped Zoom override is active. Defaults to None."))
	FGKitInputReceiverTarget DefaultZoomReceiver;

	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target"))
	bool SetDefaultLookReceiver(const FGKitInputReceiverTarget& Target);

	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target"))
	bool SetDefaultZoomReceiver(const FGKitInputReceiverTarget& Target);

	/** Push one owner-scoped Look route. The returned token can be released in any order. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target"))
	FGuid PushLookReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target);

	/** Push one owner-scoped Zoom route. The returned token can be released in any order. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera", meta=(AutoCreateRefTerm="Target"))
	FGuid PushZoomReceiver(UObject* ScopeOwner, const FGKitInputReceiverTarget& Target);

	/** Push Look and Zoom to one explicit Operator with one atomic owner token. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera")
	FGuid PushCameraControl(UObject* ScopeOwner, UGKitCameraOperatorComponent* Operator);

	/** Release only the route override represented by this token. Releasing twice is safe. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Camera")
	bool ReleaseInputRoute(FGuid RouteHandle);

	UFUNCTION(BlueprintPure, Category="GKit|Input|Camera")
	UObject* GetEffectiveLookReceiver() const;

	UFUNCTION(BlueprintPure, Category="GKit|Input|Camera")
	UObject* GetEffectiveZoomReceiver() const;

	/** Owner-scoped temporary camera policy. Releasing one owner never clears another system's block. */
	void SetCameraInputBlocked(FGuid PolicyOwner, bool bBlocked);
	void ClearCameraInputPolicy(FGuid PolicyOwner);

	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsGameplayInputAvailable() const { return bGameplayInputAvailable; }

	/** False asks gameplay interaction components to cancel and release active Press/Hold actions. */
	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsWorldInteractionAvailable() const { return bWorldInteractionAvailable; }

	/** Camera Look/Zoom can remain available in Loading or the active Inspect context while gameplay movement is disabled. UIOnly and owner-scoped camera blocks remain authoritative. */
	UFUNCTION(BlueprintPure, Category="GKit|Input")
	bool IsCameraInputAvailable() const { return bCameraInputAvailable; }

	UFUNCTION(BlueprintPure, Category="GKit|Input")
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
