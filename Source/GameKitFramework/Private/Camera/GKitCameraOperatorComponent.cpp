#include "Camera/GKitCameraOperatorComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraConstraintsComposerComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Camera/GKitSpringArmComponent.h"
#include "Camera/GKitCameraDiagnostics.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/SceneComponent.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraOperator, Log, All);

namespace GKitCameraDebugGeometry
{
	constexpr float LocalAxisLength = 25.0f;
	constexpr float LocalAxisGap = 5.0f;
	constexpr float LongLineStart = 40.0f;
	constexpr float LongLineMaxLength = 280.0f;
	static_assert(LocalAxisLength + LocalAxisGap < LongLineStart,
		"Long camera debug links must begin beyond the short local axes.");
}

namespace GKitCameraDiagnostics
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> CVarCameraLifecycleLogging(
		TEXT("gkit.Camera.DebugLifecycle"), 0,
		TEXT("Emit gated GKit camera component registration, reference rebind, initialization, fallback-spawn, and Director evaluation-lease diagnostics."),
		ECVF_Default);
#endif

	bool IsLifecycleLoggingEnabled()
	{
#if !UE_BUILD_SHIPPING
		return CVarCameraLifecycleLogging.GetValueOnAnyThread() != 0;
#else
		return false;
#endif
	}
}

namespace
{
	void LogOperatorLifecycle(const TCHAR* Event, const UGKitCameraOperatorComponent* Operator)
	{
		if (!GKitCameraDiagnostics::IsLifecycleLoggingEnabled() || !IsValid(Operator)) return;
		AActor* Owner = Operator->GetOwner();
		UCameraComponent* Camera = Operator->GetCamera();
		UE_LOG(LogGKitCameraOperator, Log,
			TEXT("[Lifecycle][Frame=%llu] %s Operator=%s(%p) Owner=%s(%p) Camera=%s(%p)"),
			static_cast<unsigned long long>(GFrameCounter), Event,
			*GetNameSafe(Operator), static_cast<const void*>(Operator),
			*GetNameSafe(Owner), static_cast<const void*>(Owner),
			*GetNameSafe(Camera), static_cast<const void*>(Camera));
	}

	bool IsTargetValidInWorld(const FGKitCameraTarget& Target, const UWorld* ExpectedWorld)
	{
		if (!Target.IsValidTarget()) return false;
		if (Target.bUseWorldTransform) return !Target.WorldTransform.ContainsNaN();
		if (IsValid(Target.Component))
			return Target.Component->GetWorld() == ExpectedWorld
				&& (Target.Socket.IsNone() || Target.Component->DoesSocketExist(Target.Socket));
		return IsValid(Target.Actor) && Target.Actor->GetWorld() == ExpectedWorld && Target.Socket.IsNone();
	}

	bool HasReference(const FComponentReference& Reference)
	{
		return Reference.ComponentProperty != NAME_None || !Reference.PathToComponent.IsEmpty()
			|| Reference.OverrideComponent.IsValid() || Reference.OverrideComponent.IsStale()
			|| Reference.OtherActor.IsValid() || Reference.OtherActor.IsStale();
	}

	template<typename TComponentType>
	TComponentType* ResolveOptionalReference(AActor* Owner, const FComponentReference& Reference,
		const TCHAR* Label, bool& bWarnedUnresolved, const bool bWarnOnFailure = true)
	{
		if (!IsValid(Owner)) return nullptr;
		if (!HasReference(Reference))
		{
			bWarnedUnresolved = false;
			return nullptr;
		}
		const bool bStaleExplicitComponentOnly = Reference.OverrideComponent.IsStale()
			&& Reference.ComponentProperty == NAME_None && Reference.PathToComponent.IsEmpty();
		const bool bStaleExternalActorOnly = Reference.OtherActor.IsStale()
			&& Reference.ComponentProperty == NAME_None && Reference.PathToComponent.IsEmpty()
			&& !Reference.OverrideComponent.IsValid() && !Reference.OverrideComponent.IsStale();
		if (bStaleExplicitComponentOnly || bStaleExternalActorOnly)
		{
			if (bWarnOnFailure && !bWarnedUnresolved)
			{
				UE_LOG(LogGKitCameraOperator, Warning,
					TEXT("Camera Operator on %s cannot resolve its %s component reference because its explicit component or Referenced Actor was destroyed; it will retry while the reference remains assigned."),
					*GetNameSafe(Owner), Label);
				bWarnedUnresolved = true;
			}
			return nullptr;
		}
		TComponentType* Component = Cast<TComponentType>(Reference.GetComponent(Owner));
		if (!IsValid(Component) || Component->GetOwner() != Owner)
		{
			if (bWarnOnFailure && !bWarnedUnresolved)
			{
				UE_LOG(LogGKitCameraOperator, Warning,
					TEXT("Camera Operator on %s cannot currently resolve its %s component reference (Referenced Actor=%s); the reference will be retried while it remains assigned."),
					*GetNameSafe(Owner), Label, *GetNameSafe(Reference.OtherActor.Get()));
				bWarnedUnresolved = true;
			}
			return nullptr;
		}
		bWarnedUnresolved = false;
		return Component;
	}
}

UGKitCameraOperatorComponent::UGKitCameraOperatorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UGKitCameraOperatorComponent::OnRegister()
{
	Super::OnRegister();
	bReferenceCacheInitialized = false;
	LogOperatorLifecycle(TEXT("OnRegister"), this);
}

void UGKitCameraOperatorComponent::OnUnregister()
{
	LogOperatorLifecycle(TEXT("OnUnregister"), this);
	bReferenceCacheInitialized = false;
	ReleaseSpringArmEvaluationOwnership();
	Super::OnUnregister();
}

void UGKitCameraOperatorComponent::BeginPlay()
{
	Super::BeginPlay();
	LogOperatorLifecycle(TEXT("BeginPlay"), this);
	ResolveReferences();
	if (APawn* Pawn = Cast<APawn>(GetOwner()))
		if (!bOwningControllerExplicit) OwningController = Cast<APlayerController>(Pawn->GetController());
	SetComponentTickEnabled((bAutoEvaluate || HasDebugLayersEnabled()) && !bDirectorEvaluationOwned);
	if (SpringArm.IsValid()) AcquireSpringArmEvaluationOwnership(SpringArm.Get());
}

void UGKitCameraOperatorComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LogOperatorLifecycle(TEXT("EndPlay"), this);
	ReleaseSpringArmEvaluationOwnership();
	SetDirectorEvaluationEnabled(false);
	Super::EndPlay(EndPlayReason);
}

void UGKitCameraOperatorComponent::TickComponent(
	const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (bDirectorEvaluationOwned) return;
	if (bAutoEvaluate) Evaluate(DeltaTime);
	else if (HasDebugLayersEnabled())
	{
		ResolveReferences();
		DrawDebugRig();
	}
}

void UGKitCameraOperatorComponent::SetOwningController(APlayerController* Controller)
{
	OwningController = IsValid(Controller) ? Controller : nullptr;
	bOwningControllerExplicit = IsValid(Controller);
	bSnapPending = true;
}

void UGKitCameraOperatorComponent::SetDirectorEvaluationEnabled(
	const bool bEnabled, const bool bSuppressDebugWhenReleased)
{
	// A released lease returns the component to standalone behavior, including its own
	// requested diagnostics. Keep the parameter for native-call compatibility.
	(void)bSuppressDebugWhenReleased;
	if (bEnabled == bDirectorEvaluationOwned) return;
	LogOperatorLifecycle(bEnabled ? TEXT("DirectorEvaluationLeaseAcquire") : TEXT("DirectorEvaluationLeaseRelease"), this);
	if (bEnabled)
	{
		bTickEnabledBeforeDirectorOwnership = HasBegunPlay() ? IsComponentTickEnabled() : bAutoEvaluate;
		bDirectorEvaluationOwned = true;
		SetComponentTickEnabled(false);
	}
	else
	{
		bDirectorEvaluationOwned = false;
		SetComponentTickEnabled(HasBegunPlay()
			? (bTickEnabledBeforeDirectorOwnership || HasDebugLayersEnabled())
			: (bAutoEvaluate || HasDebugLayersEnabled()));
	}
}

void UGKitCameraOperatorComponent::AcquireSpringArmEvaluationOwnership(UGKitSpringArmComponent* ExpectedArm)
{
	if (!IsValid(ExpectedArm) || SpringArm.Get() != ExpectedArm) return;
	if (bOwnsSpringArmTick && EvaluationOwnedArm.Get() == ExpectedArm) return;
	ReleaseSpringArmEvaluationOwnership();
	EvaluationOwnedArm = ExpectedArm;
	bSpringArmTickEnabledBeforeOwnership = ExpectedArm->IsComponentTickEnabled();
	bOwnsSpringArmTick = true;
	ExpectedArm->SetComponentTickEnabled(false);
}

void UGKitCameraOperatorComponent::ReleaseSpringArmEvaluationOwnership()
{
	if (bOwnsSpringArmTick)
		if (UGKitSpringArmComponent* Arm = EvaluationOwnedArm.Get())
			Arm->SetComponentTickEnabled(bSpringArmTickEnabledBeforeOwnership);
	EvaluationOwnedArm.Reset();
	bOwnsSpringArmTick = false;
}

bool UGKitCameraOperatorComponent::ResolveReferences()
{
	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return false;
	const bool bReferenceDefinitionsCurrent = AnchorReferenceCache.IsCurrent(AnchorReference, Owner)
		&& FocusReferenceCache.IsCurrent(FocusReference, Owner)
		&& SpringArmReferenceCache.IsCurrent(SpringArmReference, Owner)
		&& CameraReferenceCache.IsCurrent(CameraReference, Owner)
		&& ComposerReferenceCache.IsCurrent(ConstraintsComposerReference, Owner);
	if (bReferenceCacheInitialized && bReferenceDefinitionsCurrent)
	{
		if (Camera.IsValid() && Camera->GetOwner() == Owner)
		{
			bReferencesResolved = true;
			bCameraReferenceRecoveryPending = false;
			return true;
		}
		if (!IsCameraReferenceRecoveryPending())
		{
			bCameraReferenceRecoveryPending = false;
			return false;
		}
	}

	const bool bHadReferenceCache = bReferenceCacheInitialized;
	AnchorReferenceCache.ResetWarningForDefinitionChange(AnchorReference);
	FocusReferenceCache.ResetWarningForDefinitionChange(FocusReference);
	SpringArmReferenceCache.ResetWarningForDefinitionChange(SpringArmReference);
	CameraReferenceCache.ResetWarningForDefinitionChange(CameraReference);
	ComposerReferenceCache.ResetWarningForDefinitionChange(ConstraintsComposerReference);
	const bool bReferenceDefinitionChanged = bHadReferenceCache
		&& (!(AnchorReferenceCache.Definition == AnchorReference)
			|| !(FocusReferenceCache.Definition == FocusReference)
			|| !(SpringArmReferenceCache.Definition == SpringArmReference)
			|| !(CameraReferenceCache.Definition == CameraReference)
			|| !(ComposerReferenceCache.Definition == ConstraintsComposerReference));
	UGKitCameraTrackingComponent* OldAnchor = Anchor.Get();
	UGKitCameraTrackingComponent* OldFocus = Focus.Get();
	UGKitSpringArmComponent* OldSpringArm = SpringArm.Get();
	UCameraComponent* OldCamera = Camera.Get();
	UGKitCameraConstraintsComposerComponent* OldComposer = ConstraintsComposer.Get();

	UGKitCameraTrackingComponent* NewAnchor = ResolveOptionalReference<UGKitCameraTrackingComponent>(
		Owner, AnchorReference, TEXT("Anchor"), AnchorReferenceCache.bWarnedUnresolved);
	UGKitCameraTrackingComponent* NewFocus = ResolveOptionalReference<UGKitCameraTrackingComponent>(
		Owner, FocusReference, TEXT("Aim Target"), FocusReferenceCache.bWarnedUnresolved);
	UGKitSpringArmComponent* NewSpringArm = ResolveOptionalReference<UGKitSpringArmComponent>(
		Owner, SpringArmReference, TEXT("Spring Arm"), SpringArmReferenceCache.bWarnedUnresolved);
	UGKitCameraConstraintsComposerComponent* NewComposer = ResolveOptionalReference<UGKitCameraConstraintsComposerComponent>(
		Owner, ConstraintsComposerReference, TEXT("Constraints Composer"), ComposerReferenceCache.bWarnedUnresolved);
	UCameraComponent* NewCamera = ResolveOptionalReference<UCameraComponent>(
		Owner, CameraReference, TEXT("Camera"), CameraReferenceCache.bWarnedUnresolved, false);

	const bool bAnchorChanged = OldAnchor != NewAnchor;
	const bool bFocusChanged = OldFocus != NewFocus;
	const bool bSpringArmChanged = OldSpringArm != NewSpringArm;
	const bool bCameraChanged = OldCamera != NewCamera;
	const bool bComposerChanged = OldComposer != NewComposer;
	const bool bComponentSetChanged = !bHadReferenceCache || bReferenceDefinitionChanged || bAnchorChanged || bFocusChanged
		|| bSpringArmChanged || bCameraChanged || bComposerChanged;
	if (bSpringArmChanged) ReleaseSpringArmEvaluationOwnership();
	Anchor = NewAnchor;
	Focus = NewFocus;
	SpringArm = NewSpringArm;
	ConstraintsComposer = NewComposer;
	Camera = NewCamera;
	AnchorReferenceCache.Capture(AnchorReference, NewAnchor);
	FocusReferenceCache.Capture(FocusReference, NewFocus);
	SpringArmReferenceCache.Capture(SpringArmReference, NewSpringArm);
	CameraReferenceCache.Capture(CameraReference, NewCamera);
	ComposerReferenceCache.Capture(ConstraintsComposerReference, NewComposer);
	bReferenceCacheInitialized = true;
	bReferencesResolved = IsValid(NewCamera) && NewCamera->GetOwner() == Owner;

	if (bComponentSetChanged && bHadReferenceCache && GKitCameraDiagnostics::IsLifecycleLoggingEnabled())
	{
		UE_LOG(LogGKitCameraOperator, Log,
			TEXT("[Lifecycle][Frame=%llu] ReferenceRebind Operator=%s(%p) Owner=%s(%p) Camera=%s(%p)->%s(%p) Anchor=%s(%p)->%s(%p) Aim=%s(%p)->%s(%p) SpringArm=%s(%p)->%s(%p) Composer=%s(%p)->%s(%p)"),
			static_cast<unsigned long long>(GFrameCounter), *GetNameSafe(this), static_cast<const void*>(this),
			*GetNameSafe(Owner), static_cast<const void*>(Owner),
			*GetNameSafe(OldCamera), static_cast<const void*>(OldCamera), *GetNameSafe(NewCamera), static_cast<const void*>(NewCamera),
			*GetNameSafe(OldAnchor), static_cast<const void*>(OldAnchor), *GetNameSafe(NewAnchor), static_cast<const void*>(NewAnchor),
			*GetNameSafe(OldFocus), static_cast<const void*>(OldFocus), *GetNameSafe(NewFocus), static_cast<const void*>(NewFocus),
			*GetNameSafe(OldSpringArm), static_cast<const void*>(OldSpringArm), *GetNameSafe(NewSpringArm), static_cast<const void*>(NewSpringArm),
			*GetNameSafe(OldComposer), static_cast<const void*>(OldComposer), *GetNameSafe(NewComposer), static_cast<const void*>(NewComposer));
	}

	if (bSpringArmChanged)
	{
		DesiredArmLength = -1.0f;
		DesiredSpringArmRelativeRotation = SpringArm.IsValid() ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
		bHasDesiredSpringArmRelativeRotation = false;
		if (HasBegunPlay() && SpringArm.IsValid()) AcquireSpringArmEvaluationOwnership(SpringArm.Get());
	}
	if (bAnchorChanged && Anchor.IsValid()) Anchor->SnapToTarget();
	if (bFocusChanged && Focus.IsValid()) Focus->SnapToTarget();
	if ((bCameraChanged || bFocusChanged || bComposerChanged) && ConstraintsComposer.IsValid())
		ConstraintsComposer->ResetComposition();
	if (bComponentSetChanged)
	{
		LastEvaluatedFrame = MAX_uint64;
		bSnapPending = true;
	}

	if (!bReferencesResolved)
	{
		const bool bCameraReferenceConfigured = FResolvedComponentReference::HasConfiguredReference(CameraReference);
		if ((bHadResolvedCameraReference || bCameraReferenceConfigured) && !bCameraReferenceRecoveryPending)
		{
			bCameraReferenceRecoveryPending = true;
			CameraReferenceRecoveryExpiresFrame = GFrameCounter + 2;
		}
		if (!bWarnedMissingCameraReference)
		{
			UE_LOG(LogGKitCameraOperator, Warning, TEXT("Camera Operator on %s requires an explicit Camera Component owned by that source Actor."), *GetNameSafe(Owner));
			bWarnedMissingCameraReference = true;
		}
		return false;
	}
	bWarnedMissingCameraReference = false;
	bHadResolvedCameraReference = true;
	bCameraReferenceRecoveryPending = false;

	if (APawn* Pawn = Cast<APawn>(Owner))
		if (!bOwningControllerExplicit) OwningController = Cast<APlayerController>(Pawn->GetController());
	if (!bAuthoredCameraCaptured || bCameraChanged)
	{
		AuthoredCameraRelativeTransform = Camera->GetRelativeTransform();
		AuthoredCameraWorldRotation = Camera->GetComponentQuat();
		bAuthoredCameraCaptured = true;
	}
	if (ConstraintsComposer.IsValid() && !Focus.IsValid() && !bWarnedComposerMissingFocus)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("Constraints Composer on %s requires an optional Focus tracking component; composition is inactive until one is assigned."),
			*GetNameSafe(Owner));
		bWarnedComposerMissingFocus = true;
	}
	else if (Focus.IsValid())
	{
		bWarnedComposerMissingFocus = false;
	}
	const bool bLookAtFocusUnavailable = AimMode == EGKitCameraAimMode::LookAtFocus
		&& (!Focus.IsValid() || !Focus->HasValidTrackingSource());
	if (bLookAtFocusUnavailable && !bWarnedLookAtWithoutFocus)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("Camera Operator on %s uses Look At Tracked Aim Target but has no valid Aim Target source; authored rotation is used until the target resolves."),
			*GetNameSafe(Owner));
	}
	bWarnedLookAtWithoutFocus = bLookAtFocusUnavailable;
	const bool bExternalNativeControlRotation = SpringArm.IsValid()
		&& SpringArm->bUsePawnControlRotation && !Cast<APawn>(Owner);
	if (bExternalNativeControlRotation && !bWarnedExternalPawnControlRotation)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("SpringArm on external camera source %s has Use Pawn Control Rotation enabled, but UE 5.8 only reads ControlRotation from an owning Pawn; use Operator Control Rotation for this external rig."),
			*GetNameSafe(Owner));
	}
	bWarnedExternalPawnControlRotation = bExternalNativeControlRotation;
	const bool bNativeArmConflict = UsesNativePawnControlRotationArm()
		&& SpringArm->ArmRotationMode == EGKitArmRotationMode::Override;
	if (bNativeArmConflict && !bWarnedNativeArmConflict)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("SpringArm on Pawn %s selects both native Pawn Control Rotation and Operator Override. Native ownership takes precedence; disable one rotation writer."),
			*GetNameSafe(Owner));
	}
	bWarnedNativeArmConflict = bNativeArmConflict;
	const bool bNativeCameraControlRotation = UsesNativePawnControlRotationCamera();
	if (bNativeCameraControlRotation && AimMode != EGKitCameraAimMode::ControllerControlRotation
		&& !bWarnedNativeCameraRotationSource)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("Camera Component on Pawn %s uses native Pawn Control Rotation. It overrides Operator rotation at GetCameraView; select Controller Control Rotation as the continuous Rotation Source."),
			*GetNameSafe(Owner));
	}
	bWarnedNativeCameraRotationSource = bNativeCameraControlRotation
		&& AimMode != EGKitCameraAimMode::ControllerControlRotation;
	const bool bNativeCameraComposerConflict = bNativeCameraControlRotation && ConstraintsComposer.IsValid();
	if (bNativeCameraComposerConflict && !bWarnedNativeCameraComposerConflict)
	{
		UE_LOG(LogGKitCameraOperator, Warning,
			TEXT("Constraints Composer on %s cannot own the final POV while a native Pawn Control Rotation Camera Component overwrites orientation during GetCameraView; use an Operator-owned camera rotation for composed views."),
			*GetNameSafe(Owner));
	}
	bWarnedNativeCameraComposerConflict = bNativeCameraComposerConflict;
	if (HasBegunPlay() && SpringArm.IsValid()) AcquireSpringArmEvaluationOwnership(SpringArm.Get());
	return true;
}

bool UGKitCameraOperatorComponent::UsesControllerRotation() const
{
	return AimMode == EGKitCameraAimMode::ControllerControlRotation
		|| UsesNativePawnControlRotationArm() || UsesNativePawnControlRotationCamera();
}

bool UGKitCameraOperatorComponent::UsesNativePawnControlRotationArm() const
{
	return SpringArm.IsValid() && SpringArm->bUsePawnControlRotation
		&& Cast<APawn>(SpringArm->GetOwner()) != nullptr;
}

bool UGKitCameraOperatorComponent::UsesNativePawnControlRotationCamera() const
{
	return Camera.IsValid() && Camera->bUsePawnControlRotation
		&& Cast<APawn>(Camera->GetOwner()) != nullptr;
}

bool UGKitCameraOperatorComponent::UsesOperatorArmOrbit() const
{
	return SpringArm.IsValid() && SpringArm->ArmRotationMode == EGKitArmRotationMode::Override
		&& !UsesNativePawnControlRotationArm();
}

void UGKitCameraOperatorComponent::SetSpringArmRotationTarget(const FRotator& Rotation, const bool bSnap)
{
	if (!SpringArm.IsValid() || Rotation.ContainsNaN()) return;

	const FRotator Target = Rotation.GetNormalized();
	const float InterpolationSpeed = FMath::IsFinite(SpringArm->RotationInterpolationSpeed)
		? FMath::Max(0.0f, SpringArm->RotationInterpolationSpeed) : 0.0f;
	if (bSnap || InterpolationSpeed <= 0.0f)
	{
		SpringArm->SetRelativeRotation(Target);
		DesiredSpringArmRelativeRotation = Target;
		bHasDesiredSpringArmRelativeRotation = false;
		return;
	}

	DesiredSpringArmRelativeRotation = Target;
	bHasDesiredSpringArmRelativeRotation = true;
}

void UGKitCameraOperatorComponent::UpdateSpringArmRotation(const float DeltaTime, const bool bSnap)
{
	if (!SpringArm.IsValid() || !bHasDesiredSpringArmRelativeRotation) return;

	const float InterpolationSpeed = FMath::IsFinite(SpringArm->RotationInterpolationSpeed)
		? FMath::Max(0.0f, SpringArm->RotationInterpolationSpeed) : 0.0f;
	if (bSnap || InterpolationSpeed <= 0.0f)
	{
		SpringArm->SetRelativeRotation(DesiredSpringArmRelativeRotation);
		bHasDesiredSpringArmRelativeRotation = false;
		return;
	}

	const FRotator InterpolatedRotation = FMath::RInterpTo(
		SpringArm->GetRelativeRotation(), DesiredSpringArmRelativeRotation,
		FMath::Max(0.0f, DeltaTime), InterpolationSpeed);
	SpringArm->SetRelativeRotation(InterpolatedRotation);
	if (InterpolatedRotation.Equals(DesiredSpringArmRelativeRotation, KINDA_SMALL_NUMBER))
	{
		SpringArm->SetRelativeRotation(DesiredSpringArmRelativeRotation);
		bHasDesiredSpringArmRelativeRotation = false;
	}
}

void UGKitCameraOperatorComponent::InitializeForPawn(APawn* Pawn, APlayerController* Controller, const bool bSnap)
{
	LogOperatorLifecycle(TEXT("InitializeForPawn"), this);
	if (!ResolveReferences()) return;
	OwningController = IsValid(Controller) ? Controller
		: (IsValid(Pawn) ? Cast<APlayerController>(Pawn->GetController()) : nullptr);
	bOwningControllerExplicit = IsValid(Controller);
	FRotator InitialRotation = GetAuthoredCameraWorldRotation().Rotator();
	switch (InitialOrientationSource)
	{
	case EGKitCameraInitialOrientationSource::PawnYaw:
		if (IsValid(Pawn)) InitialRotation = FRotator(0.0f, Pawn->GetActorRotation().Yaw, 0.0f);
		break;
	case EGKitCameraInitialOrientationSource::ControlRotation:
		if (IsValid(Controller)) InitialRotation = Controller->GetControlRotation();
		break;
	case EGKitCameraInitialOrientationSource::TrackedTargetRotation:
		if (Anchor.IsValid() && Anchor->HasValidTrackingSource())
			InitialRotation = Anchor->EvaluateTracking(0.0f, true).Rotator();
		break;
	case EGKitCameraInitialOrientationSource::PreserveView:
		InitialRotation = GetLogicalLookRotation();
		break;
	case EGKitCameraInitialOrientationSource::AuthoredWorld:
	default:
		break;
	}
	if (UsesOperatorArmOrbit())
	{
		const FQuat CameraRelative = AuthoredCameraRelativeTransform.GetRotation();
		const FQuat DesiredArmWorld = AimMode == EGKitCameraAimMode::ControllerControlRotation && IsValid(Controller)
			? Controller->GetControlRotation().Quaternion()
			: (InitialRotation.Quaternion() * CameraRelative.Inverse()).GetNormalized();
		const FQuat ParentWorld = SpringArm->GetAttachParent() ? SpringArm->GetAttachParent()->GetComponentQuat() : FQuat::Identity;
		SpringArm->SetRelativeRotation((ParentWorld.Inverse() * DesiredArmWorld).Rotator());
		LogicalViewRotation = InitialRotation;
		ControlledCameraRotation = FRotator::ZeroRotator;
		bHasLogicalRotation = false;
	}
	else
	{
		LogicalViewRotation = InitialRotation;
		ControlledCameraRotation = LogicalViewRotation;
		bHasLogicalRotation = true;
	}
	ResetTransientState();
	Evaluate(0.0f, bSnap);
}

void UGKitCameraOperatorComponent::ReinitializeForPawn(APawn* Pawn, APlayerController* Controller)
{
	LogOperatorLifecycle(TEXT("ReinitializeForPawn"), this);
	ResolveReferences();
	if (bAlignControlRotationOnReinitialize
		&& IsValid(Controller) && Controller->IsLocalController()
		&& InitialOrientationSource != EGKitCameraInitialOrientationSource::ControlRotation)
	{
		FRotator Alignment = GetAuthoredCameraWorldRotation().Rotator();
		switch (InitialOrientationSource)
		{
		case EGKitCameraInitialOrientationSource::PawnYaw:
			if (IsValid(Pawn)) Alignment = FRotator(0.0f, Pawn->GetActorRotation().Yaw, 0.0f);
			break;
		case EGKitCameraInitialOrientationSource::TrackedTargetRotation:
			if (Anchor.IsValid() && Anchor->HasValidTrackingSource()) Alignment = Anchor->EvaluateTracking(0.0f, true).Rotator();
			break;
		case EGKitCameraInitialOrientationSource::PreserveView:
			Alignment = GetLogicalLookRotation();
			break;
		case EGKitCameraInitialOrientationSource::AuthoredWorld:
		default:
			break;
		}
		if (AimMode == EGKitCameraAimMode::ControllerControlRotation
			&& !UsesNativePawnControlRotationCamera()
			&& InitialOrientationSource != EGKitCameraInitialOrientationSource::PreserveView)
		{
			// InitialOrientationSource describes the desired camera view. Remove the authored local camera offset
			// once when rebasing so the continuous Controller source reproduces that view after applying the offset.
			Alignment = (Alignment.Quaternion() * AuthoredCameraRelativeTransform.GetRotation().Inverse()).Rotator();
		}
		if (!Alignment.ContainsNaN()) Controller->SetControlRotation(Alignment);
	}
	InitializeForPawn(Pawn, Controller, true);
}

bool UGKitCameraOperatorComponent::SetAnchorTarget(const FGKitCameraTarget& Target, const bool bSnap)
{
	if (!ResolveReferences() || !Anchor.IsValid()) return false;
	const bool bClear = !Target.bUseWorldTransform && Target.Actor == nullptr
		&& Target.Component == nullptr && Target.Socket.IsNone();
	if (!bClear && !IsTargetValidInWorld(Target, GetWorld())) return false;
	ApplyTarget(Anchor.Get(), bClear ? EGKitCameraTargetAction::Clear : EGKitCameraTargetAction::Set, Target, bSnap);
	bSnapPending |= bSnap;
	if (!bDirectorEvaluationOwned) Evaluate(0.0f, bSnap);
	return true;
}

bool UGKitCameraOperatorComponent::SetAimTarget(const FGKitCameraTarget& Target, const bool bSnap)
{
	if (!ResolveReferences() || !Focus.IsValid()) return false;
	const bool bClear = !Target.bUseWorldTransform && Target.Actor == nullptr
		&& Target.Component == nullptr && Target.Socket.IsNone();
	if (!bClear && !IsTargetValidInWorld(Target, GetWorld())) return false;
	ApplyTarget(Focus.Get(), bClear ? EGKitCameraTargetAction::Clear : EGKitCameraTargetAction::Set, Target, bSnap);
	bSnapPending |= bSnap;
	if (!bDirectorEvaluationOwned) Evaluate(0.0f, bSnap);
	return true;
}

bool UGKitCameraOperatorComponent::SetAimWorldPoint(const FVector WorldPoint, const bool bSnap)
{
	if (WorldPoint.ContainsNaN()) return false;
	FGKitCameraTarget Target;
	Target.bUseWorldTransform = true;
	Target.WorldTransform.SetLocation(WorldPoint);
	return SetAimTarget(Target, bSnap);
}

FGKitCameraOperatorRuntimeState UGKitCameraOperatorComponent::CaptureRuntimeState() const
{
	FGKitCameraOperatorRuntimeState State;
	State.LogicalViewRotation = LogicalViewRotation;
	State.ControlledCameraRotation = ControlledCameraRotation;
	State.AimRotation = AimRotation;
	State.bHasLogicalRotation = bHasLogicalRotation;
	if (SpringArm.IsValid())
	{
		if (!UsesNativePawnControlRotationArm())
		{
			State.SpringArmRelativeRotation = SpringArm->GetRelativeRotation();
		}
		State.ArmLength = DesiredArmLength >= 0.0f ? DesiredArmLength : SpringArm->TargetArmLength;
	}
	if (ConstraintsComposer.IsValid())
	{
		State.ScreenPosition = ConstraintsComposer->ScreenPosition;
		State.ComposerRotation = ConstraintsComposer->GetResolvedCompositionRotation();
		State.bComposerInitialized = ConstraintsComposer->IsCompositionInitialized();
	}
	State.bValid = true;
	return State;
}

void UGKitCameraOperatorComponent::ResumeRuntimeState(const FGKitCameraOperatorRuntimeState& State)
{
	if (!State.bValid || !ResolveReferences()) return;
	LogicalViewRotation = State.LogicalViewRotation;
	ControlledCameraRotation = State.ControlledCameraRotation;
	AimRotation = State.AimRotation;
	bHasLogicalRotation = State.bHasLogicalRotation;
	if (SpringArm.IsValid() && !UsesNativePawnControlRotationArm())
	{
		SpringArm->SetRelativeRotation(State.SpringArmRelativeRotation);
	}
	if (SpringArm.IsValid())
	{
		if (FMath::IsFinite(State.ArmLength) && State.ArmLength >= 0.0f)
		{
			DesiredArmLength = FMath::Clamp(State.ArmLength,
				FMath::Min(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength),
				FMath::Max(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength));
		}
	}
	if (ConstraintsComposer.IsValid())
	{
		ConstraintsComposer->SetScreenPosition(State.ScreenPosition);
		ConstraintsComposer->RestoreCompositionState(State.ComposerRotation, State.bComposerInitialized);
	}
	ResetTransientState();
	if (FMath::IsFinite(State.ArmLength) && State.ArmLength >= 0.0f) DesiredArmLength = State.ArmLength;
	if (ConstraintsComposer.IsValid())
		ConstraintsComposer->RestoreCompositionState(State.ComposerRotation, State.bComposerInitialized);
	if (Anchor.IsValid()) Anchor->EvaluateTracking(0.0f, true);
	if (Focus.IsValid()) Focus->EvaluateTracking(0.0f, true);
	if (SpringArm.IsValid()) SpringArm->UpdateCameraArm(0.0f, true, DesiredArmLength >= 0.0f ? DesiredArmLength : SpringArm->TargetArmLength);
	bSnapPending = false;
	LastEvaluatedFrame = MAX_uint64;
	Evaluate(0.0f, false);
}

void UGKitCameraOperatorComponent::ApplyTarget(UGKitCameraTrackingComponent* Track,
	const EGKitCameraTargetAction Action, const FGKitCameraTarget& Target, const bool bSnap)
{
	if (!IsValid(Track) || Action == EGKitCameraTargetAction::Keep) return;
	Track->ApplyTarget(Target, Action, bSnap);
}

FGKitCameraTarget UGKitCameraOperatorComponent::CaptureTarget(const UGKitCameraTrackingComponent* Track,
	EGKitCameraTargetAction& OutAction) const
{
	if (IsValid(Track)) return Track->CaptureTarget(OutAction);
	OutAction = EGKitCameraTargetAction::Clear;
	return FGKitCameraTarget();
}

bool UGKitCameraOperatorComponent::ApplyActivation(const FGKitCameraActivation& Activation, const bool bSnap)
{
	if (!ResolveReferences()) return false;
	if ((Activation.AnchorAction == EGKitCameraTargetAction::Set && !Anchor.IsValid())
		|| (Activation.FocusAction == EGKitCameraTargetAction::Set && !Focus.IsValid())) return false;
	ApplyTarget(Anchor.Get(), Activation.AnchorAction, Activation.Anchor, bSnap);
	ApplyTarget(Focus.Get(), Activation.FocusAction, Activation.Focus, bSnap);
	bSnapPending |= bSnap;
	return true;
}

FGKitCameraActivation UGKitCameraOperatorComponent::CaptureActivation() const
{
	FGKitCameraActivation Result;
	Result.Anchor = CaptureTarget(Anchor.Get(), Result.AnchorAction);
	Result.Focus = CaptureTarget(Focus.Get(), Result.FocusAction);
	return Result;
}

void UGKitCameraOperatorComponent::SetLogicalViewRotation(const FRotator Rotation, const bool bSnap)
{
	if (Rotation.ContainsNaN()) return;
	if (UsesOperatorArmOrbit())
	{
		const FQuat CameraRelative = Camera.IsValid() ? AuthoredCameraRelativeTransform.GetRotation() : FQuat::Identity;
		const FQuat DesiredArmWorld = (Rotation.Quaternion() * CameraRelative.Inverse()).GetNormalized();
		const FQuat ParentWorld = SpringArm->GetAttachParent() ? SpringArm->GetAttachParent()->GetComponentQuat() : FQuat::Identity;
		SetSpringArmRotationTarget((ParentWorld.Inverse() * DesiredArmWorld).Rotator(), bSnap);
		LogicalViewRotation = Rotation.GetNormalized();
		bHasLogicalRotation = false;
	}
	else
	{
		LogicalViewRotation = Rotation.GetNormalized();
		ControlledCameraRotation = LogicalViewRotation;
		bHasLogicalRotation = true;
	}
	bSnapPending |= bSnap;
}

FRotator UGKitCameraOperatorComponent::GetLogicalLookRotation() const
{
	if (UsesNativePawnControlRotationCamera())
		return OwningController.IsValid() ? OwningController->GetControlRotation() : AuthoredCameraWorldRotation.Rotator();
	if (AimMode == EGKitCameraAimMode::LookAtFocus) return AimRotation;
	if (AimMode == EGKitCameraAimMode::ControllerControlRotation)
		return OwningController.IsValid() ? OwningController->GetControlRotation() : AuthoredCameraWorldRotation.Rotator();
	if (UsesOperatorArmOrbit())
	{
		return (SpringArm->GetComponentQuat() * AuthoredCameraRelativeTransform.GetRotation()).Rotator();
	}
	if (AimMode == EGKitCameraAimMode::Controlled && bHasLogicalRotation)
		return ControlledCameraRotation;
	return GetAuthoredCameraWorldRotation().Rotator();
}

void UGKitCameraOperatorComponent::AddLookInput(const FVector2D DeltaDegrees)
{
	const bool bAcceptsLook = AimMode == EGKitCameraAimMode::Controlled
		|| (AimMode == EGKitCameraAimMode::LookAtFocus && UsesOperatorArmOrbit());
	if (DeltaDegrees.ContainsNaN() || !bAcceptsLook) return;
	if (!bHasLogicalRotation)
	{
		LogicalViewRotation = UsesOperatorArmOrbit()
			? (SpringArm->GetComponentQuat() * AuthoredCameraRelativeTransform.GetRotation()).Rotator()
			: (Camera.IsValid() ? Camera->GetComponentRotation() : FRotator::ZeroRotator);
		ControlledCameraRotation = LogicalViewRotation;
		if (!UsesOperatorArmOrbit()) bHasLogicalRotation = true;
	}
	LogicalViewRotation.Yaw = FRotator::NormalizeAxis(LogicalViewRotation.Yaw + DeltaDegrees.X);
	LogicalViewRotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(LogicalViewRotation.Pitch + DeltaDegrees.Y), -89.0f, 89.0f);
	if (UsesOperatorArmOrbit())
	{
		const FRotator Current = bHasDesiredSpringArmRelativeRotation
			? DesiredSpringArmRelativeRotation : SpringArm->GetRelativeRotation();
		const FRotator RelativeRotation(
			FMath::Clamp(FRotator::NormalizeAxis(Current.Pitch + DeltaDegrees.Y), SpringArm->MinimumPitch, SpringArm->MaximumPitch),
			FMath::Clamp(FRotator::NormalizeAxis(Current.Yaw + DeltaDegrees.X), SpringArm->MinimumYaw, SpringArm->MaximumYaw),
			SpringArm->bAllowBoomRoll ? Current.Roll : 0.0f);
		SetSpringArmRotationTarget(RelativeRotation, false);
		LogicalViewRotation = (SpringArm->GetComponentQuat() * AuthoredCameraRelativeTransform.GetRotation()).Rotator();
	}
	else
	{
		ControlledCameraRotation = LogicalViewRotation;
	}
}

void UGKitCameraOperatorComponent::AddZoomInput(const float Axis)
{
	if (!FMath::IsFinite(Axis) || !SpringArm.IsValid()) return;
	if (DesiredArmLength < 0.0f) DesiredArmLength = SpringArm->TargetArmLength;
	DesiredArmLength = FMath::Clamp(DesiredArmLength - Axis * ZoomUnitsPerInput,
		FMath::Min(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength),
		FMath::Max(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength));
}

void UGKitCameraOperatorComponent::ReceiveLook_Implementation(const FVector2D DeltaDegrees)
{
	AddLookInput(DeltaDegrees);
}

void UGKitCameraOperatorComponent::ReceiveZoom_Implementation(const float Axis)
{
	AddZoomInput(Axis);
}

FQuat UGKitCameraOperatorComponent::GetAuthoredCameraWorldRotation() const
{
	if (!Camera.IsValid()) return AuthoredCameraWorldRotation;
	if (USceneComponent* Parent = Camera->GetAttachParent())
	{
		const FTransform ParentSocket = Parent->GetSocketTransform(Camera->GetAttachSocketName(), RTS_World);
		return (ParentSocket.GetRotation() * AuthoredCameraRelativeTransform.GetRotation()).GetNormalized();
	}
	return AuthoredCameraWorldRotation;
}

FQuat UGKitCameraOperatorComponent::ResolveBaseAim(const FVector& CameraLocation, const float DeltaTime, const bool bSnap)
{
	FQuat Desired = GetAuthoredCameraWorldRotation();
	if (AimMode == EGKitCameraAimMode::ControllerControlRotation || UsesNativePawnControlRotationCamera())
	{
		if (UsesNativePawnControlRotationCamera())
		{
			if (APlayerController* Controller = OwningController.Get())
				Desired = Controller->GetControlRotation().Quaternion();
		}
		else if (UsesNativePawnControlRotationArm())
		{
			Desired = GetAuthoredCameraWorldRotation();
		}
		else if (APlayerController* Controller = OwningController.Get())
			Desired = (Controller->GetControlRotation().Quaternion()
				* AuthoredCameraRelativeTransform.GetRotation()).GetNormalized();
	}
	else if (AimMode == EGKitCameraAimMode::Controlled && bHasLogicalRotation)
	{
		if (UsesOperatorArmOrbit())
			Desired = (SpringArm->GetComponentQuat() * AuthoredCameraRelativeTransform.GetRotation()).GetNormalized();
		else Desired = ControlledCameraRotation.Quaternion();
	}
	else if (AimMode == EGKitCameraAimMode::LookAtFocus && Focus.IsValid() && Focus->HasValidTrackingSource())
	{
		const FVector Direction = Focus->GetResolvedWorldTransform().GetLocation() - CameraLocation;
		if (!Direction.IsNearlyZero() && !Direction.ContainsNaN()) Desired = FRotationMatrix::MakeFromX(Direction.GetSafeNormal()).ToQuat();
	}
	const float EffectiveDamping = AimMode == EGKitCameraAimMode::LookAtFocus ? AimDampingSpeed : 0.0f;
	if (bSnap || EffectiveDamping <= 0.0f || DeltaTime <= 0.0f)
	{
		AimRotation = Desired.Rotator();
	}
	else
	{
		const float Alpha = 1.0f - FMath::Exp(-EffectiveDamping * DeltaTime);
		AimRotation = FQuat::Slerp(AimRotation.Quaternion(), Desired, FMath::Clamp(Alpha, 0.0f, 1.0f)).GetNormalized().Rotator();
	}
	return AimRotation.Quaternion();
}

void UGKitCameraOperatorComponent::Evaluate(const float DeltaTime, const bool bForceSnap)
{
	if (!ResolveReferences()) return;
	if (!bOwningControllerExplicit)
	{
		if (const APawn* Pawn = Cast<APawn>(GetOwner()))
		{
			APlayerController* CurrentController = Cast<APlayerController>(Pawn->GetController());
			if (OwningController.Get() != CurrentController)
			{
				OwningController = CurrentController;
				bSnapPending = true;
			}
		}
	}
	if (!bForceSnap && LastEvaluatedFrame == GFrameCounter) return;
	LastEvaluatedFrame = GFrameCounter;
	const bool bSnap = bForceSnap || bSnapPending;
	if (Anchor.IsValid()) Anchor->EvaluateTracking(DeltaTime, bSnap);
	if (Focus.IsValid()) Focus->EvaluateTracking(DeltaTime, bSnap);
	if (UsesControllerRotation() && !OwningController.IsValid() && !bWarnedMissingController)
	{
		UE_LOG(LogGKitCameraOperator, Warning, TEXT("Camera Operator on %s uses Controller Control Rotation but has no owning local PlayerController; authored rotation is used until one is assigned."), *GetNameSafe(GetOwner()));
		bWarnedMissingController = true;
	}
	if (UsesControllerRotation() && OwningController.IsValid()) bWarnedMissingController = false;
	if (ConstraintsComposer.IsValid() && Focus.IsValid() && !Focus->HasValidTrackingSource())
	{
		if (!bWarnedComposerFocusWithoutSource)
		{
			UE_LOG(LogGKitCameraOperator, Warning,
				TEXT("Constraints Composer on %s has an Aim Target without a valid tracking source; composition is inactive until the source is restored."),
				*GetNameSafe(GetOwner()));
			bWarnedComposerFocusWithoutSource = true;
		}
	}
	else if (Focus.IsValid() && Focus->HasValidTrackingSource())
	{
		bWarnedComposerFocusWithoutSource = false;
	}
	if (SpringArm.IsValid())
	{
		if (AimMode == EGKitCameraAimMode::ControllerControlRotation
			&& !UsesNativePawnControlRotationArm())
		{
			const FQuat CameraRelative = AuthoredCameraRelativeTransform.GetRotation();
			const FQuat ControllerRotation = OwningController.IsValid()
				? OwningController->GetControlRotation().Quaternion()
				: (AuthoredCameraWorldRotation * CameraRelative.Inverse()).GetNormalized();
			const FQuat DesiredArmWorld = ControllerRotation;
			const FQuat ParentWorld = SpringArm->GetAttachParent() ? SpringArm->GetAttachParent()->GetComponentQuat() : FQuat::Identity;
			SetSpringArmRotationTarget((ParentWorld.Inverse() * DesiredArmWorld).Rotator(), bSnap);
		}
		UpdateSpringArmRotation(DeltaTime, bSnap);
		SpringArm->SetCollisionIgnoredActor(Anchor.IsValid() ? Anchor->TargetActor.Get() : nullptr);
		const float ArmLength = DesiredArmLength >= 0.0f ? DesiredArmLength : SpringArm->TargetArmLength;
		SpringArm->UpdateCameraArm(DeltaTime, bSnap, ArmLength);
		if (Anchor.IsValid())
		{
			const float MinLength = FMath::Min(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength);
			const float MaxLength = FMath::Max(SpringArm->MinimumArmLength, SpringArm->MaximumArmLength);
			const float ZoomAlpha = MaxLength > MinLength
				? FMath::Clamp((SpringArm->TargetArmLength - MinLength) / (MaxLength - MinLength), 0.0f, 1.0f)
				: 1.0f;
			Anchor->SetNormalizedZoomAlpha(ZoomAlpha);
		}
		if (UsesOperatorArmOrbit())
		{
			LogicalViewRotation = (SpringArm->GetComponentQuat() * AuthoredCameraRelativeTransform.GetRotation()).Rotator();
		}
	}
	const bool bCompose = ConstraintsComposer.IsValid() && Focus.IsValid() && Focus->HasValidTrackingSource()
		&& !UsesNativePawnControlRotationCamera();
	if (Camera.IsValid())
	{
		FQuat Rotation = ResolveBaseAim(Camera->GetComponentLocation(), DeltaTime, bSnap);
		if (bCompose && Focus.IsValid())
		{
			FQuat Composed;
			if (ConstraintsComposer->ComposeAim(Camera->GetComponentLocation(), Rotation,
				Focus->GetResolvedWorldTransform().GetLocation(), Camera.Get(), DeltaTime, bSnap, Composed)) Rotation = Composed;
		}
		const bool bLookAtTargetOwnsCameraOrientation = AimMode == EGKitCameraAimMode::LookAtFocus
			&& !UsesNativePawnControlRotationCamera();
		const bool bArmOwnsCameraOrientation = !bCompose && !bLookAtTargetOwnsCameraOrientation
			&& (UsesNativePawnControlRotationCamera()
			|| (SpringArm.IsValid() && (UsesOperatorArmOrbit()
				|| AimMode == EGKitCameraAimMode::ControllerControlRotation
				|| (UsesNativePawnControlRotationArm() && AimMode == EGKitCameraAimMode::InheritAuthored))));
		if (!bArmOwnsCameraOrientation)
		{
			// Clear a preceding Composer world correction by publishing the current base
			// rotation without changing the authored relative transform.
			Camera->SetWorldRotation(Rotation);
		}
		FinalCameraRotation = UsesNativePawnControlRotationCamera() && OwningController.IsValid()
			? OwningController->GetControlRotation() : Camera->GetComponentRotation();
	}
	bSnapPending = false;
	DrawDebugRig();
}

void UGKitCameraOperatorComponent::DrawDebugRig() const
{
	if (!GetWorld()) return;
	if (bDrawAnchorDebug && Anchor.IsValid()) Anchor->DrawDebugTracking();
	if (bDrawAimDebug && Focus.IsValid()) Focus->DrawDebugTracking();
	if (bDrawSpringArmDebug && SpringArm.IsValid()) SpringArm->DrawDebugArm();
	if ((!bDrawDebug && !bDrawAimDebug && !bDrawControllerDebug) || !Camera.IsValid()) return;

	const FVector CameraLocation = Camera->GetComponentLocation();
	const FVector CameraForward = Camera->GetForwardVector();
	const FVector CameraUp = Camera->GetUpVector();
	UWorld* World = GetWorld();
	if (bDrawDebug)
	{
		DrawDebugPoint(World, CameraLocation, 6.0f, FColor::White, false, 0.0f);
		DrawDebugDirectionalArrow(World, CameraLocation, CameraLocation + CameraForward * GKitCameraDebugGeometry::LocalAxisLength,
			4.0f, FColor::White, false, 0.0f, 0, 1.0f);
	}
	if (bDrawAimDebug && Focus.IsValid() && Focus->HasValidTrackingSource())
	{
		const FVector AimTargetLocation = Focus->GetResolvedWorldTransform().GetLocation();
		const FVector AimDelta = AimTargetLocation - CameraLocation;
		const FVector AimDirection = AimDelta.GetSafeNormal();
		const float AimDistance = AimDelta.Size();
		DrawDebugPoint(World, AimTargetLocation, 6.0f, FColor(255, 0, 255), false, 0.0f);
		if (AimDistance > GKitCameraDebugGeometry::LongLineStart)
		{
			const float DisplayLength = FMath::Min(AimDistance - GKitCameraDebugGeometry::LongLineStart,
				GKitCameraDebugGeometry::LongLineMaxLength);
			const FVector LineOffset = CameraUp * 3.0f;
			const FVector LongStart = CameraLocation + AimDirection * GKitCameraDebugGeometry::LongLineStart + LineOffset;
			const FVector AimEnd = LongStart + AimDirection * DisplayLength;
			DrawDebugDirectionalArrow(World, LongStart, AimEnd, 3.0f,
				FColor(255, 0, 255), false, 0.0f, 0, 0.0f);
			DrawDebugString(World, AimEnd, FString::Printf(TEXT("Aim %.0f cm"), AimDistance),
				nullptr, FColor(255, 0, 255), 0.0f, true);
		}
	}
	if (bDrawControllerDebug && OwningController.IsValid())
	{
		const FVector ControlDirection = OwningController->GetControlRotation().Vector();
		const FVector ControllerOrigin = CameraLocation - CameraUp * 3.0f;
		DrawDebugDirectionalArrow(World, ControllerOrigin,
			ControllerOrigin + ControlDirection * GKitCameraDebugGeometry::LocalAxisLength,
			4.0f, FColor::Cyan, false, 0.0f, 0, 1.0f);
	}
}

void UGKitCameraOperatorComponent::SetDebugLayers(const bool bDrawRig, const bool bDrawAnchor,
	const bool bDrawAim, const bool bDrawSpringArm, const bool bDrawController, const bool bDrawComposer)
{
	bDrawDebug = bDrawRig;
	bDrawAnchorDebug = bDrawAnchor;
	bDrawAimDebug = bDrawAim;
	bDrawSpringArmDebug = bDrawSpringArm;
	bDrawControllerDebug = bDrawController;
	ResolveReferences();
	if (ConstraintsComposer.IsValid()) ConstraintsComposer->bDrawDebug = bDrawComposer;
	if (!bDirectorEvaluationOwned)
		SetComponentTickEnabled(bAutoEvaluate || HasDebugLayersEnabled());
}

bool UGKitCameraOperatorComponent::HasDebugLayersEnabled() const
{
	return bDrawDebug || bDrawAnchorDebug || bDrawAimDebug || bDrawSpringArmDebug
		|| bDrawControllerDebug || (ConstraintsComposer.IsValid() && ConstraintsComposer->bDrawDebug);
}

void UGKitCameraOperatorComponent::SetCollisionIgnoredActor(AActor* Actor)
{
	if (SpringArm.IsValid()) SpringArm->SetCollisionIgnoredActor(Actor);
}

void UGKitCameraOperatorComponent::ResetTransientState()
{
	LastEvaluatedFrame = MAX_uint64;
	bSnapPending = true;
	DesiredArmLength = SpringArm.IsValid() ? SpringArm->TargetArmLength : -1.0f;
	DesiredSpringArmRelativeRotation = SpringArm.IsValid() ? SpringArm->GetRelativeRotation() : FRotator::ZeroRotator;
	bHasDesiredSpringArmRelativeRotation = false;
	if (Anchor.IsValid()) Anchor->SnapToTarget();
	if (Focus.IsValid()) Focus->SnapToTarget();
	if (ConstraintsComposer.IsValid()) ConstraintsComposer->ResetComposition();
}
