#include "Camera/GKitCameraOperatorComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Camera/GKitTargetCameraActor.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

namespace
{
	template <typename TComponent>
	TComponent* ResolveAuthoredComponentReference(AActor* Owner, TComponent* AuthoredReference)
	{
		if (!IsValid(Owner) || !IsValid(AuthoredReference)) return nullptr;
		if (AuthoredReference->GetOwner() == Owner) return AuthoredReference;

		TArray<UActorComponent*> OwnerComponents;
		Owner->GetComponents(OwnerComponents);
		TComponent* Match = nullptr;
		for (UActorComponent* OwnerComponent : OwnerComponents)
		{
			TComponent* Candidate = Cast<TComponent>(OwnerComponent);
			if (!IsValid(Candidate)) continue;

			TSet<const UObject*> VisitedArchetypes;
			for (const UObject* Archetype = Candidate->GetArchetype();
				Archetype && !VisitedArchetypes.Contains(Archetype);
				Archetype = Archetype->GetArchetype())
			{
				VisitedArchetypes.Add(Archetype);
				if (Archetype != AuthoredReference) continue;
				if (Match) return nullptr;
				Match = Candidate;
				break;
			}
		}
		return Match;
	}

	float BlendFloat(float A, float B, float Alpha) { return FMath::Lerp(A, B, Alpha); }
	FVector BlendVector(const FVector& A, const FVector& B, float Alpha) { return FMath::Lerp(A, B, Alpha); }
	FRotator BlendRotator(const FRotator& A, const FRotator& B, float Alpha) { return FMath::Lerp(A, B, Alpha).GetNormalized(); }

	FGKitCameraTrackingSettings BlendTracking(const FGKitCameraTrackingSettings& A,
		const FGKitCameraTrackingSettings& B, float Alpha)
	{
		FGKitCameraTrackingSettings Result = Alpha < 1.0f ? A : B;
		Result.PositionOffset = BlendVector(A.PositionOffset, B.PositionOffset, Alpha);
		Result.RotationOffset = BlendRotator(A.RotationOffset, B.RotationOffset, Alpha);
		Result.PositionDampingSpeed = BlendFloat(A.PositionDampingSpeed, B.PositionDampingSpeed, Alpha);
		Result.RotationDampingSpeed = BlendFloat(A.RotationDampingSpeed, B.RotationDampingSpeed, Alpha);
		Result.VelocityLookAheadSeconds = BlendFloat(A.VelocityLookAheadSeconds, B.VelocityLookAheadSeconds, Alpha);
		Result.MaximumLookAheadDistance = BlendFloat(A.MaximumLookAheadDistance, B.MaximumLookAheadDistance, Alpha);
		Result.LookAheadDampingSpeed = BlendFloat(A.LookAheadDampingSpeed, B.LookAheadDampingSpeed, Alpha);
		Result.StopReturnDuration = BlendFloat(A.StopReturnDuration, B.StopReturnDuration, Alpha);
		return Result;
	}

	template <typename TComponent>
	const TComponent* GetAuthoredTemplate(const TComponent* Component)
	{
		if (!IsValid(Component)) return nullptr;
		if (const TComponent* Archetype = Cast<TComponent>(Component->GetArchetype())) return Archetype;
		return Component;
	}
}

UGKitCameraOperatorComponent::UGKitCameraOperatorComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	FGKitCameraOperatorProfile Exploration;
	Exploration.ModeId = TEXT("Exploration");
	Profiles.Add(Exploration);

	FGKitCameraOperatorProfile Isometric;
	Isometric.ModeId = TEXT("Isometric");
	Isometric.AnchorTracking.bOverride = true;
	Isometric.AnchorTracking.Settings.PositionOffset = FVector(0.0f, 0.0f, 100.0f);
	Isometric.AnchorTracking.Settings.PositionDampingSpeed = 8.0f;
	Isometric.AnchorTracking.Settings.RotationDampingSpeed = 6.0f;
	Isometric.AnchorTracking.Settings.VelocityLookAheadSeconds = 0.15f;
	Isometric.AnchorTracking.Settings.MaximumLookAheadDistance = 240.0f;
	Isometric.AnchorTracking.Settings.bTrackTargetRotation = false;
	Isometric.SpringArm.bOverride = true;
	Isometric.SpringArm.RotationMode = EGKitArmRotationMode::Inherit;
	Isometric.SpringArm.ArmLength = 850.0f;
	Isometric.SpringArm.MinimumArmLength = 400.0f;
	Isometric.SpringArm.MaximumArmLength = 1400.0f;
	Isometric.SpringArm.bEnableCameraLag = false;
	Isometric.SpringArm.bEnableCameraRotationLag = false;
	Isometric.Camera.bOverride = true;
	Isometric.Camera.FieldOfView = 55.0f;
	Isometric.Control.bOverride = true;
	Isometric.Control.InputRouting = EGKitCameraInputRouting::None;
	Isometric.Control.PawnRotationPolicyId = TEXT("Independent");
	Isometric.Control.ControlRotationSyncPolicy = EGKitCameraControlRotationSyncPolicy::Preserve;
	Profiles.Add(Isometric);

	FGKitCameraOperatorProfile Armed;
	Armed.ModeId = TEXT("Armed");
	Armed.SpringArm.bOverride = true;
	Armed.SpringArm.ArmLength = 430.0f;
	Armed.SpringArm.MinimumArmLength = 150.0f;
	Armed.SpringArm.MaximumArmLength = 1400.0f;
	Armed.SpringArm.SocketOffset = FVector(0.0f, 58.0f, 8.0f);
	Armed.Camera.bOverride = true;
	Armed.Camera.FieldOfView = 88.0f;
	Armed.Control.bOverride = true;
	Armed.Control.PawnRotationPolicyId = TEXT("AlwaysAlign");
	Profiles.Add(Armed);

	FGKitCameraOperatorProfile Targeting = Armed;
	Targeting.ModeId = TEXT("Targeting");
	Targeting.SpringArm.ArmLength = 245.0f;
	Targeting.SpringArm.SocketOffset = FVector(0.0f, 42.0f, 5.0f);
	Targeting.SpringArm.bEnableCameraLag = true;
	Targeting.SpringArm.CameraLagSpeed = 18.0f;
	Targeting.SpringArm.bEnableCameraRotationLag = true;
	Targeting.SpringArm.CameraRotationLagSpeed = 18.0f;
	Targeting.Camera.FieldOfView = 72.0f;
	Profiles.Add(Targeting);

	FGKitCameraOperatorProfile LookAt;
	LookAt.ModeId = TEXT("LookAt");
	LookAt.Camera.bOverride = true;
	LookAt.Camera.AimMode = EGKitCameraAimMode::LookAt;
	LookAt.Camera.CameraAimDampingSpeed = 10.0f;
	LookAt.Control.bOverride = true;
	LookAt.Control.InputRouting = EGKitCameraInputRouting::None;
	LookAt.Control.ControlRotationSyncPolicy = EGKitCameraControlRotationSyncPolicy::Preserve;
	Profiles.Add(LookAt);

	FGKitCameraPawnRotationPolicy Independent;
	Independent.ID = TEXT("Independent");
	PawnRotationPolicies.Add(Independent);

	FGKitCameraPawnRotationPolicy MovementAlign;
	MovementAlign.ID = TEXT("MovementAlign");
	MovementAlign.bOrientRotationToMovement = true;
	PawnRotationPolicies.Add(MovementAlign);

	FGKitCameraPawnRotationPolicy AlwaysAlign;
	AlwaysAlign.ID = TEXT("AlwaysAlign");
	AlwaysAlign.bUseControllerRotationYaw = true;
	PawnRotationPolicies.Add(AlwaysAlign);
}

bool UGKitCameraOperatorComponent::ResolveReferences()
{
	if (bReferencesResolved && CameraAnchor.IsValid() && AimTarget.IsValid()
		&& SpringArm.IsValid() && Camera.IsValid()) return true;
	AActor* Owner = GetOwner();
	if (!IsValid(Owner)) return false;

	CameraAnchor = Cast<UGKitCameraTrackingComponent>(CameraAnchorComponentReference.GetComponent(Owner));
	AimTarget = Cast<UGKitCameraTrackingComponent>(AimTargetComponentReference.GetComponent(Owner));
	SpringArm = Cast<UGKitSpringArmComponent>(SpringArmComponentReference.GetComponent(Owner));
	Camera = Cast<UCameraComponent>(CameraComponentReference.GetComponent(Owner));

	// Existing Blueprint assets still serialize component templates in these legacy properties.
	// Resolve them only when the new standard FComponentReference fields have not been authored.
	if (!CameraAnchor.IsValid()) CameraAnchor = ResolveAuthoredComponentReference(Owner, CameraAnchorReference.Get());
	if (!AimTarget.IsValid()) AimTarget = ResolveAuthoredComponentReference(Owner, AimTargetReference.Get());
	if (!SpringArm.IsValid()) SpringArm = ResolveAuthoredComponentReference(Owner, SpringArmReference.Get());
	if (!SpringArm.IsValid()) SpringArm = ResolveAuthoredComponentReference(Owner, CameraBoomReference.Get());
	if (!Camera.IsValid()) Camera = ResolveAuthoredComponentReference(Owner, CameraReference.Get());

	const bool bValid = CameraAnchor.IsValid() && AimTarget.IsValid() && SpringArm.IsValid() && Camera.IsValid()
		&& CameraAnchor->GetOwner() == Owner && AimTarget->GetOwner() == Owner
		&& SpringArm->GetOwner() == Owner && Camera->GetOwner() == Owner
		&& SpringArm->GetAttachParent() == CameraAnchor.Get() && Camera->GetAttachParent() == SpringArm.Get()
		&& AimTarget->GetAttachParent() == CameraAnchor->GetAttachParent();
	if (!bValid)
	{
		UE_LOG(LogTemp, Error, TEXT("%s Camera Operator needs exactly one explicit Anchor, sibling AimTarget, GKit Spring Arm and Camera reference in the authored hierarchy."), *GetNameSafe(Owner));
		bReferencesResolved = false;
		return false;
	}

	CameraAnchor->PrimaryComponentTick.SetTickFunctionEnable(false);
	AimTarget->PrimaryComponentTick.SetTickFunctionEnable(false);
	SpringArm->PrimaryComponentTick.SetTickFunctionEnable(false);
	bReferencesResolved = true;
	CaptureAuthoredState();
	return true;
}

void UGKitCameraOperatorComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!ResolveReferences()) return;
	if (!FindProfile(DefaultModeId))
	{
		UE_LOG(LogTemp, Error, TEXT("%s Camera Operator Default Mode '%s' does not exist in Modes; the rig will not evaluate."),
			*GetNameSafe(GetOwner()), *DefaultModeId.ToString());
		return;
	}
	ApplyProfile(0.0f, true);
}

void UGKitCameraOperatorComponent::CaptureAuthoredState()
{
	if (!bReferencesResolved) return;
	const UGKitCameraTrackingComponent* AnchorDefaults = GetAuthoredTemplate(CameraAnchor.Get());
	const UGKitCameraTrackingComponent* AimDefaults = GetAuthoredTemplate(AimTarget.Get());
	const UGKitSpringArmComponent* BoomDefaults = GetAuthoredTemplate(SpringArm.Get());
	const UCameraComponent* CameraDefaults = GetAuthoredTemplate(Camera.Get());
	if (!AnchorDefaults || !AimDefaults || !BoomDefaults || !CameraDefaults) return;

	RigDefaults = FGKitCameraOperatorSettings();
	RigDefaults.AnchorTracking = AnchorDefaults->TrackingSettings;
	RigDefaults.AimTracking = AimDefaults->TrackingSettings;
	RigDefaults.ArmRotationMode = BoomDefaults->ArmRotationMode;
	RigDefaults.BoomRelativeRotation = BoomDefaults->GetRelativeRotation();
	RigDefaults.ArmLength = BoomDefaults->TargetArmLength;
	RigDefaults.MinimumArmLength = BoomDefaults->MinimumArmLength;
	RigDefaults.MaximumArmLength = BoomDefaults->MaximumArmLength;
	RigDefaults.TargetOffset = BoomDefaults->TargetOffset;
	RigDefaults.SocketOffset = BoomDefaults->SocketOffset;
	RigDefaults.bUseArmLengthOffsetRange = BoomDefaults->bUseArmLengthOffsetRange;
	RigDefaults.MinimumTargetOffset = BoomDefaults->bUseArmLengthOffsetRange ? BoomDefaults->MinimumTargetOffset : BoomDefaults->TargetOffset;
	RigDefaults.MaximumTargetOffset = BoomDefaults->bUseArmLengthOffsetRange ? BoomDefaults->MaximumTargetOffset : BoomDefaults->TargetOffset;
	RigDefaults.MinimumSocketOffset = BoomDefaults->bUseArmLengthOffsetRange ? BoomDefaults->MinimumSocketOffset : BoomDefaults->SocketOffset;
	RigDefaults.MaximumSocketOffset = BoomDefaults->bUseArmLengthOffsetRange ? BoomDefaults->MaximumSocketOffset : BoomDefaults->SocketOffset;
	RigDefaults.bDoCollisionTest = BoomDefaults->bDoCollisionTest;
	RigDefaults.bEnableCameraLag = BoomDefaults->bEnableCameraLag;
	RigDefaults.CameraLagSpeed = BoomDefaults->CameraLagSpeed;
	RigDefaults.CameraLagMaxDistance = BoomDefaults->CameraLagMaxDistance;
	RigDefaults.bEnableCameraRotationLag = BoomDefaults->bEnableCameraRotationLag;
	RigDefaults.CameraRotationLagSpeed = BoomDefaults->CameraRotationLagSpeed;
	RigDefaults.MinimumPitch = BoomDefaults->MinimumPitch;
	RigDefaults.MaximumPitch = BoomDefaults->MaximumPitch;
	RigDefaults.MinimumYaw = BoomDefaults->MinimumYaw;
	RigDefaults.MaximumYaw = BoomDefaults->MaximumYaw;
	RigDefaults.bAllowBoomRoll = BoomDefaults->bAllowBoomRoll;
	RigDefaults.bUseAimTarget = bDefaultUseAimTarget;
	RigDefaults.AimMode = DefaultAimMode;
	RigDefaults.FieldOfView = CameraDefaults->FieldOfView;
	RigDefaults.CameraAimDampingSpeed = DefaultCameraAimDampingSpeed;
	RigDefaults.bPreserveAimRoll = bDefaultPreserveAimRoll;
	RigDefaults.InputRouting = DefaultInputRouting;
	RigDefaults.ControlRotationSyncPolicy = DefaultControlRotationSyncPolicy;
	RigDefaults.PawnRotationInterpolationSpeed = DefaultPawnRotationInterpolationSpeed;
	if (const FGKitCameraPawnRotationPolicy* DefaultPolicy = FindPawnRotationPolicy(DefaultPawnRotationPolicyId))
		RigDefaults.PawnRotationPolicy = *DefaultPolicy;
	else
		RigDefaults.PawnRotationPolicy = MakeLegacyPawnRotationPolicy(DefaultPawnRotationIntent);

	AuthoredBoomRelativeTransform = BoomDefaults->GetRelativeTransform();
	AuthoredCameraRelativeTransform = CameraDefaults->GetRelativeTransform();
	CurrentOrbitRotation = SpringArm->GetSocketRotation(USpringArmComponent::SocketName);
	CurrentControlledCameraRotation = Camera->GetComponentRotation();
	bAuthoredBoomUsePawnControlRotation = BoomDefaults->bUsePawnControlRotation;
	bAuthoredBoomInheritPitch = BoomDefaults->bInheritPitch;
	bAuthoredBoomInheritYaw = BoomDefaults->bInheritYaw;
	bAuthoredBoomInheritRoll = BoomDefaults->bInheritRoll;
	bDefaultsCaptured = true;
}

void UGKitCameraOperatorComponent::RefreshRigDefaults()
{
	if (!ResolveReferences()) return;
	CaptureAuthoredState();
	bProfileInitialized = false;
	bSnapPending = true;
	LastEvaluatedFrame = MAX_uint64;
}

const FGKitCameraOperatorProfile* UGKitCameraOperatorComponent::FindProfile(const FName ModeId) const
{
	if (ModeId.IsNone()) return nullptr;
	return Profiles.FindByPredicate([ModeId](const FGKitCameraOperatorProfile& Profile)
	{
		return Profile.ModeId == ModeId;
	});
}

TArray<FString> UGKitCameraOperatorComponent::GetAvailableModeOptions() const
{
	TArray<FString> Result;
	for (const FGKitCameraOperatorProfile& Profile : Profiles)
	{
		if (!Profile.ModeId.IsNone()) Result.AddUnique(Profile.ModeId.ToString());
	}
	return Result;
}

TArray<FString> UGKitCameraOperatorComponent::GetAvailablePawnRotationPolicyOptions() const
{
	TArray<FString> Result;
	for (const FGKitCameraPawnRotationPolicy& Policy : PawnRotationPolicies)
	{
		if (!Policy.ID.IsNone()) Result.AddUnique(Policy.ID.ToString());
	}
	return Result;
}

const FGKitCameraPawnRotationPolicy* UGKitCameraOperatorComponent::FindPawnRotationPolicy(const FName PolicyId) const
{
	return PolicyId.IsNone() ? nullptr : PawnRotationPolicies.FindByPredicate([PolicyId](const FGKitCameraPawnRotationPolicy& Policy)
	{
		return Policy.ID == PolicyId;
	});
}

FGKitCameraPawnRotationPolicy UGKitCameraOperatorComponent::MakeLegacyPawnRotationPolicy(const EGKitCameraControlPolicy LegacyPolicy)
{
	FGKitCameraPawnRotationPolicy Policy;
	switch (LegacyPolicy)
	{
	case EGKitCameraControlPolicy::MovementOriented:
		Policy.ID = TEXT("MovementAlign");
		Policy.bOrientRotationToMovement = true;
		break;
	case EGKitCameraControlPolicy::CameraFacing:
		Policy.ID = TEXT("AlwaysAlign");
		Policy.bUseControllerRotationYaw = true;
		break;
	default:
		Policy.ID = TEXT("Independent");
		break;
	}
	return Policy;
}

TArray<FName> UGKitCameraOperatorComponent::GetAvailableModeIds() const
{
	TArray<FName> Result;
	for (const FGKitCameraOperatorProfile& Profile : Profiles)
	{
		if (!Profile.ModeId.IsNone()) Result.AddUnique(Profile.ModeId);
	}
	return Result;
}

FGKitCameraOperatorSettings UGKitCameraOperatorComponent::ResolveProfile(const FGKitCameraOperatorProfile& Profile) const
{
	FGKitCameraOperatorSettings Result = RigDefaults;
	if (Profile.AnchorTracking.bOverride)
	{
		Result.bAnchorEnabled = Profile.AnchorTracking.bEnabled;
		if (Profile.AnchorTracking.bEnabled) Result.AnchorTracking = Profile.AnchorTracking.Settings;
	}
	if (Profile.SpringArm.bOverride)
	{
		Result.bSpringArmEnabled = Profile.SpringArm.bEnabled;
		if (Profile.SpringArm.bEnabled)
		{
			const FGKitCameraSpringArmOverride& Arm = Profile.SpringArm;
			Result.ArmRotationMode = Arm.RotationMode;
			if (Arm.RotationMode == EGKitArmRotationMode::Inherit && Arm.bOverrideRelativeRotation)
				Result.BoomRelativeRotation = Arm.RelativeRotation.GetNormalized();
			Result.ArmLength = Arm.ArmLength;
			Result.MinimumArmLength = Arm.MinimumArmLength;
			Result.MaximumArmLength = Arm.MaximumArmLength;
			Result.TargetOffset = Arm.TargetOffset;
			Result.SocketOffset = Arm.SocketOffset;
			Result.bDoCollisionTest = Arm.bDoCollisionTest;
			Result.bEnableCameraLag = Arm.bEnableCameraLag;
			Result.CameraLagSpeed = Arm.CameraLagSpeed;
			Result.CameraLagMaxDistance = Arm.CameraLagMaxDistance;
			Result.bEnableCameraRotationLag = Arm.bEnableCameraRotationLag;
			Result.CameraRotationLagSpeed = Arm.CameraRotationLagSpeed;
			Result.MinimumPitch = Arm.MinimumPitch;
			Result.MaximumPitch = Arm.MaximumPitch;
			Result.MinimumYaw = Arm.MinimumYaw;
			Result.MaximumYaw = Arm.MaximumYaw;
			Result.bAllowBoomRoll = Arm.bAllowBoomRoll;
		}
	}
	if (Profile.Aiming.bOverride)
	{
		Result.bAimingEnabled = Profile.Aiming.bEnabled;
		if (Profile.Aiming.bEnabled)
		{
			Result.bUseAimTarget = Profile.Aiming.bUseAimTarget;
			Result.AimTracking = Profile.Aiming.TrackingSettings;
		}
	}
	if (Profile.Camera.bOverride)
	{
		Result.bCameraEnabled = Profile.Camera.bEnabled;
		if (Profile.Camera.bEnabled)
		{
			Result.AimMode = Profile.Camera.AimMode;
			Result.FieldOfView = Profile.Camera.FieldOfView;
			Result.CameraOffset = Profile.Camera.CameraOffset;
			Result.CameraRotationOffset = Profile.Camera.CameraRotationOffset;
			Result.ControlledCameraRotation = Profile.Camera.ControlledCameraRotation;
			Result.CameraAimDampingSpeed = Profile.Camera.CameraAimDampingSpeed;
			Result.bPreserveAimRoll = Profile.Camera.bPreserveAimRoll;
		}
	}
	const bool bHasCameraOffsetRangeOverride = Profile.Camera.bOverride && Profile.Camera.bEnabled
		&& Profile.Camera.bOverrideArmLengthOffsetRange;
	if (bHasCameraOffsetRangeOverride)
	{
		Result.bUseArmLengthOffsetRange = Profile.Camera.bUseArmLengthOffsetRange;
		if (Result.bUseArmLengthOffsetRange)
		{
			Result.MinimumTargetOffset = Profile.Camera.MinimumTargetOffset;
			Result.MaximumTargetOffset = Profile.Camera.MaximumTargetOffset;
			Result.MinimumSocketOffset = Profile.Camera.MinimumSocketOffset;
			Result.MaximumSocketOffset = Profile.Camera.MaximumSocketOffset;
		}
		else
		{
			Result.MinimumTargetOffset = Result.MaximumTargetOffset = Result.TargetOffset;
			Result.MinimumSocketOffset = Result.MaximumSocketOffset = Result.SocketOffset;
		}
	}
	if (Profile.Control.bOverride)
	{
		Result.bControlEnabled = Profile.Control.bEnabled;
		if (Profile.Control.bEnabled)
		{
			Result.InputRouting = Profile.Control.InputRouting;
			Result.ControlRotationSyncPolicy = Profile.Control.ControlRotationSyncPolicy;
			if (const FGKitCameraPawnRotationPolicy* Policy = FindPawnRotationPolicy(Profile.Control.PawnRotationPolicyId))
			{
				Result.PawnRotationPolicy = *Policy;
			}
			else
			{
				Result.PawnRotationPolicy = MakeLegacyPawnRotationPolicy(Profile.Control.PawnRotationIntent);
			}
			Result.PawnRotationInterpolationSpeed = Profile.Control.PawnRotationInterpolationSpeed;
		}
	}
	return Result;
}

bool UGKitCameraOperatorComponent::SetActiveProfile(const FName ModeId, const float BlendTime)
{
	const FGKitCameraOperatorProfile* Profile = FindProfile(ModeId);
	if (!Profile || !ResolveReferences()) return false;
	const FGKitCameraOperatorSettings NewSettings = ResolveProfile(*Profile);
	if (!bProfileInitialized)
	{
		CurrentSettings = TransitionStartSettings = TargetSettings = NewSettings;
		ActiveProfileId = ModeId;
		bProfileInitialized = true;
		bSnapPending = true;
		return true;
	}
	if (ActiveProfileId == ModeId) return true;

	TransitionStartSettings = CurrentSettings;
	TargetSettings = NewSettings;
	ProfileBlendTime = FMath::Max(0.0f, BlendTime);
	ProfileBlendElapsed = 0.0f;
	ActiveProfileId = ModeId;
	bArmRestoreInProgress = TransitionStartSettings.ArmRotationMode == EGKitArmRotationMode::Override
		&& TargetSettings.ArmRotationMode == EGKitArmRotationMode::Inherit;
	bCameraRestoreInProgress = TransitionStartSettings.AimMode != EGKitCameraAimMode::Inherit
		&& TargetSettings.AimMode == EGKitCameraAimMode::Inherit;
	if (bArmRestoreInProgress && SpringArm.IsValid()) CurrentOrbitRotation = SpringArm->GetSocketRotation(USpringArmComponent::SocketName);
	else if (TransitionStartSettings.ArmRotationMode == EGKitArmRotationMode::Inherit
		&& TargetSettings.ArmRotationMode == EGKitArmRotationMode::Override && SpringArm.IsValid())
	{
		CurrentOrbitRotation = SpringArm->GetSocketRotation(USpringArmComponent::SocketName);
	}
	if (bCameraRestoreInProgress && Camera.IsValid()) CameraAimTransitionStart = Camera->GetComponentRotation();
	if (TargetSettings.AimMode == EGKitCameraAimMode::Controlled
		&& TransitionStartSettings.AimMode != EGKitCameraAimMode::Controlled)
	{
		CurrentControlledCameraRotation = TargetSettings.ControlledCameraRotation.IsNearlyZero()
			? Camera->GetComponentRotation() : TargetSettings.ControlledCameraRotation;
	}
	bSnapPending = ProfileBlendTime <= 0.0f;
	if (bSnapPending) CurrentSettings = TargetSettings;
	return true;
}

FGKitCameraOperatorSettings UGKitCameraOperatorComponent::BlendSettings(
	const FGKitCameraOperatorSettings& A, const FGKitCameraOperatorSettings& B, const float Alpha)
{
	FGKitCameraOperatorSettings R = Alpha < 1.0f ? A : B;
	R.AnchorTracking = BlendTracking(A.AnchorTracking, B.AnchorTracking, Alpha);
	R.AimTracking = BlendTracking(A.AimTracking, B.AimTracking, Alpha);
	R.BoomRelativeRotation = FQuat::Slerp(A.BoomRelativeRotation.Quaternion(), B.BoomRelativeRotation.Quaternion(), Alpha)
		.Rotator().GetNormalized();
	R.ArmLength = BlendFloat(A.ArmLength, B.ArmLength, Alpha);
	R.MinimumArmLength = BlendFloat(A.MinimumArmLength, B.MinimumArmLength, Alpha);
	R.MaximumArmLength = BlendFloat(A.MaximumArmLength, B.MaximumArmLength, Alpha);
	R.TargetOffset = BlendVector(A.TargetOffset, B.TargetOffset, Alpha);
	R.SocketOffset = BlendVector(A.SocketOffset, B.SocketOffset, Alpha);
	const FVector AMinTarget = A.bUseArmLengthOffsetRange ? A.MinimumTargetOffset : A.TargetOffset;
	const FVector AMaxTarget = A.bUseArmLengthOffsetRange ? A.MaximumTargetOffset : A.TargetOffset;
	const FVector BMinTarget = B.bUseArmLengthOffsetRange ? B.MinimumTargetOffset : B.TargetOffset;
	const FVector BMaxTarget = B.bUseArmLengthOffsetRange ? B.MaximumTargetOffset : B.TargetOffset;
	const FVector AMinSocket = A.bUseArmLengthOffsetRange ? A.MinimumSocketOffset : A.SocketOffset;
	const FVector AMaxSocket = A.bUseArmLengthOffsetRange ? A.MaximumSocketOffset : A.SocketOffset;
	const FVector BMinSocket = B.bUseArmLengthOffsetRange ? B.MinimumSocketOffset : B.SocketOffset;
	const FVector BMaxSocket = B.bUseArmLengthOffsetRange ? B.MaximumSocketOffset : B.SocketOffset;
	R.bUseArmLengthOffsetRange = A.bUseArmLengthOffsetRange || B.bUseArmLengthOffsetRange;
	R.MinimumTargetOffset = BlendVector(AMinTarget, BMinTarget, Alpha);
	R.MaximumTargetOffset = BlendVector(AMaxTarget, BMaxTarget, Alpha);
	R.MinimumSocketOffset = BlendVector(AMinSocket, BMinSocket, Alpha);
	R.MaximumSocketOffset = BlendVector(AMaxSocket, BMaxSocket, Alpha);
	R.CameraLagSpeed = BlendFloat(A.CameraLagSpeed, B.CameraLagSpeed, Alpha);
	R.CameraLagMaxDistance = BlendFloat(A.CameraLagMaxDistance, B.CameraLagMaxDistance, Alpha);
	R.CameraRotationLagSpeed = BlendFloat(A.CameraRotationLagSpeed, B.CameraRotationLagSpeed, Alpha);
	R.MinimumPitch = BlendFloat(A.MinimumPitch, B.MinimumPitch, Alpha);
	R.MaximumPitch = BlendFloat(A.MaximumPitch, B.MaximumPitch, Alpha);
	R.MinimumYaw = BlendFloat(A.MinimumYaw, B.MinimumYaw, Alpha);
	R.MaximumYaw = BlendFloat(A.MaximumYaw, B.MaximumYaw, Alpha);
	R.FieldOfView = BlendFloat(A.FieldOfView, B.FieldOfView, Alpha);
	R.CameraOffset = BlendVector(A.CameraOffset, B.CameraOffset, Alpha);
	R.CameraRotationOffset = BlendRotator(A.CameraRotationOffset, B.CameraRotationOffset, Alpha);
	R.ControlledCameraRotation = BlendRotator(A.ControlledCameraRotation, B.ControlledCameraRotation, Alpha);
	R.CameraAimDampingSpeed = BlendFloat(A.CameraAimDampingSpeed, B.CameraAimDampingSpeed, Alpha);
	R.PawnRotationInterpolationSpeed = BlendFloat(A.PawnRotationInterpolationSpeed, B.PawnRotationInterpolationSpeed, Alpha);
	R.ArmRotationMode = Alpha < 1.0f ? A.ArmRotationMode : B.ArmRotationMode;
	R.AimMode = B.AimMode;
	R.InputRouting = B.InputRouting;
	R.ControlRotationSyncPolicy = B.ControlRotationSyncPolicy;
	R.PawnRotationPolicy = Alpha < 1.0f ? A.PawnRotationPolicy : B.PawnRotationPolicy;
	return R;
}

void UGKitCameraOperatorComponent::ApplyProfile(const float DeltaTime, const bool bForceSnap)
{
	if (!bProfileInitialized)
	{
		const FGKitCameraOperatorProfile* Initial = FindProfile(DefaultModeId);
		if (!Initial)
		{
			UE_LOG(LogTemp, Error, TEXT("%s Camera Operator requires Default Mode '%s' to be present in Modes."),
				*GetNameSafe(GetOwner()), *DefaultModeId.ToString());
			return;
		}
		CurrentSettings = TransitionStartSettings = TargetSettings = ResolveProfile(*Initial);
		ActiveProfileId = Initial->ModeId;
		bProfileInitialized = true;
	}
	if (bForceSnap) ProfileBlendElapsed = ProfileBlendTime;
	else if (ProfileBlendElapsed < ProfileBlendTime)
		ProfileBlendElapsed = FMath::Min(ProfileBlendTime, ProfileBlendElapsed + FMath::Max(0.0f, DeltaTime));

	const float LinearAlpha = ProfileBlendTime > 0.0f ? FMath::Clamp(ProfileBlendElapsed / ProfileBlendTime, 0.0f, 1.0f) : 1.0f;
	CurrentSettings = BlendSettings(TransitionStartSettings, TargetSettings, FMath::SmoothStep(0.0f, 1.0f, LinearAlpha));
	if (LinearAlpha >= 1.0f)
	{
		CurrentSettings = TargetSettings;
		if (bArmRestoreInProgress)
		{
			SpringArm->bUsePawnControlRotation = bAuthoredBoomUsePawnControlRotation;
			SpringArm->bInheritPitch = bAuthoredBoomInheritPitch;
			SpringArm->bInheritYaw = bAuthoredBoomInheritYaw;
			SpringArm->bInheritRoll = bAuthoredBoomInheritRoll;
			FTransform RestoredBoomTransform = AuthoredBoomRelativeTransform;
			RestoredBoomTransform.SetRotation(CurrentSettings.BoomRelativeRotation.Quaternion());
			SpringArm->SetRelativeTransform(RestoredBoomTransform);
			bArmRestoreInProgress = false;
		}
		bCameraRestoreInProgress = false;
	}
}

void UGKitCameraOperatorComponent::ApplyTrackingAndBoom(const float DeltaTime, const bool bForceSnap)
{
	if (!bReferencesResolved) return;
	CameraAnchor->TrackingSettings = CurrentSettings.AnchorTracking;
	AimTarget->TrackingSettings = CurrentSettings.AimTracking;
	const float MinProfileArm = FMath::Min(CurrentSettings.MinimumArmLength, CurrentSettings.MaximumArmLength);
	const float MaxProfileArm = FMath::Max(CurrentSettings.MinimumArmLength, CurrentSettings.MaximumArmLength);
	const float ZoomAlpha = MaxProfileArm > MinProfileArm
		? FMath::Clamp((CurrentSettings.ArmLength + ZoomOffset - MinProfileArm) / (MaxProfileArm - MinProfileArm), 0.0f, 1.0f) : 1.0f;
	CameraAnchor->SetNormalizedZoomAlpha(ZoomAlpha);
	AimTarget->SetNormalizedZoomAlpha(ZoomAlpha);
	const FTransform AnchorTransform = CurrentSettings.bAnchorEnabled
		? CameraAnchor->EvaluateTracking(DeltaTime, bForceSnap) : CameraAnchor->GetComponentTransform();
	if (CurrentSettings.bAimingEnabled) AimTarget->EvaluateTracking(DeltaTime, bForceSnap);

	SpringArm->ArmRotationMode = CurrentSettings.ArmRotationMode;
	SpringArm->TargetOffset = CurrentSettings.TargetOffset;
	SpringArm->SocketOffset = CurrentSettings.SocketOffset;
	SpringArm->bUseArmLengthOffsetRange = CurrentSettings.bUseArmLengthOffsetRange;
	SpringArm->MinimumTargetOffset = CurrentSettings.MinimumTargetOffset;
	SpringArm->MaximumTargetOffset = CurrentSettings.MaximumTargetOffset;
	SpringArm->MinimumSocketOffset = CurrentSettings.MinimumSocketOffset;
	SpringArm->MaximumSocketOffset = CurrentSettings.MaximumSocketOffset;
	SpringArm->bDoCollisionTest = CurrentSettings.bDoCollisionTest;
	SpringArm->bEnableCameraLag = CurrentSettings.bEnableCameraLag;
	SpringArm->CameraLagSpeed = CurrentSettings.CameraLagSpeed;
	SpringArm->CameraLagMaxDistance = CurrentSettings.CameraLagMaxDistance;
	SpringArm->bEnableCameraRotationLag = CurrentSettings.bEnableCameraRotationLag;
	SpringArm->CameraRotationLagSpeed = CurrentSettings.CameraRotationLagSpeed;
	SpringArm->MinimumPitch = CurrentSettings.MinimumPitch;
	SpringArm->MaximumPitch = CurrentSettings.MaximumPitch;
	SpringArm->MinimumYaw = CurrentSettings.MinimumYaw;
	SpringArm->MaximumYaw = CurrentSettings.MaximumYaw;
	SpringArm->bAllowBoomRoll = CurrentSettings.bAllowBoomRoll;
	SpringArm->SetCollisionIgnoredActor(CameraAnchor->TargetActor);

	const float MinArm = FMath::Min(CurrentSettings.MinimumArmLength, CurrentSettings.MaximumArmLength);
	const float MaxArm = FMath::Max(CurrentSettings.MinimumArmLength, CurrentSettings.MaximumArmLength);
	const float DesiredArm = FMath::Clamp(CurrentSettings.ArmLength + ZoomOffset, MinArm, MaxArm);
	const bool bOverride = CurrentSettings.ArmRotationMode == EGKitArmRotationMode::Override || bArmRestoreInProgress;
	if (bOverride)
	{
		SpringArm->bUsePawnControlRotation = false;
		// The Operator writes an Anchor-relative boom rotation. Preserve component/parent composition
		// so SpringArm's socket uses that world rotation without reading Controller rotation.
		SpringArm->bInheritPitch = true;
		SpringArm->bInheritYaw = true;
		SpringArm->bInheritRoll = true;
		if (bArmRestoreInProgress)
		{
			const FQuat DesiredRotation = (AnchorTransform.GetRotation() * CurrentSettings.BoomRelativeRotation.Quaternion()).GetNormalized();
			const float Alpha = ProfileBlendTime > 0.0f ? FMath::Clamp(ProfileBlendElapsed / ProfileBlendTime, 0.0f, 1.0f) : 1.0f;
			const FQuat BlendedWorldRotation = FQuat::Slerp(CurrentOrbitRotation.Quaternion(), DesiredRotation,
				FMath::SmoothStep(0.0f, 1.0f, Alpha));
			SpringArm->SetRelativeRotation((AnchorTransform.GetRotation().Inverse() * BlendedWorldRotation).Rotator());
		}
		else
		{
			CurrentOrbitRotation.Pitch = FMath::Clamp(CurrentOrbitRotation.Pitch,
				FMath::Min(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch),
				FMath::Max(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch));
			if (!CurrentSettings.bAllowBoomRoll) CurrentOrbitRotation.Roll = 0.0f;
			SpringArm->SetRelativeRotation((AnchorTransform.GetRotation().Inverse() * CurrentOrbitRotation.Quaternion()).Rotator());
		}
	}
	else
	{
		SpringArm->bUsePawnControlRotation = bAuthoredBoomUsePawnControlRotation;
		SpringArm->bInheritPitch = bAuthoredBoomInheritPitch;
		SpringArm->bInheritYaw = bAuthoredBoomInheritYaw;
		SpringArm->bInheritRoll = bAuthoredBoomInheritRoll;
		const FRotator DesiredRelativeRotation = CurrentSettings.BoomRelativeRotation.GetNormalized();
		if (!SpringArm->GetRelativeRotation().Equals(DesiredRelativeRotation, 0.01f))
			SpringArm->SetRelativeRotation(DesiredRelativeRotation);
	}

	if (CurrentSettings.bSpringArmEnabled)
		SpringArm->UpdateCameraArm(DeltaTime, bForceSnap, DesiredArm);
}

void UGKitCameraOperatorComponent::ApplyCamera(const float DeltaTime, const bool bForceSnap)
{
	if (!bReferencesResolved) return;
	if (!CurrentSettings.bCameraEnabled)
	{
		Camera->SetRelativeTransform(AuthoredCameraRelativeTransform);
		Camera->FieldOfView = RigDefaults.FieldOfView;
		return;
	}

	Camera->SetRelativeLocation(AuthoredCameraRelativeTransform.GetLocation() + CurrentSettings.CameraOffset);
	const FQuat AuthoredRelativeRotation = (AuthoredCameraRelativeTransform.GetRotation()
		* CurrentSettings.CameraRotationOffset.Quaternion()).GetNormalized();
	const FQuat InheritedWorldRotation = (SpringArm->GetSocketTransform(
		Camera->GetAttachSocketName(), ERelativeTransformSpace::RTS_World).GetRotation() * AuthoredRelativeRotation).GetNormalized();

	if (bCameraRestoreInProgress)
	{
		const float Alpha = ProfileBlendTime > 0.0f ? FMath::Clamp(ProfileBlendElapsed / ProfileBlendTime, 0.0f, 1.0f) : 1.0f;
		Camera->SetWorldRotation(FQuat::Slerp(CameraAimTransitionStart.Quaternion(), InheritedWorldRotation,
			FMath::SmoothStep(0.0f, 1.0f, Alpha)));
	}
	else if (CurrentSettings.AimMode == EGKitCameraAimMode::LookAt
		&& CurrentSettings.bAimingEnabled && CurrentSettings.bUseAimTarget)
	{
		const FVector Direction = AimTarget->GetResolvedWorldTransform().GetLocation() - Camera->GetComponentLocation();
		if (!Direction.ContainsNaN() && Direction.SizeSquared() > UE_KINDA_SMALL_NUMBER)
		{
			FRotator LookRotation = Direction.Rotation();
			LookRotation.Yaw += CurrentSettings.CameraRotationOffset.Yaw;
			LookRotation.Pitch = FMath::Clamp(LookRotation.Pitch + CurrentSettings.CameraRotationOffset.Pitch,
				FMath::Min(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch),
				FMath::Max(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch));
			const FRotator InheritedRotation = InheritedWorldRotation.Rotator();
			LookRotation.Roll = CurrentSettings.bPreserveAimRoll
				? InheritedRotation.Roll + CurrentSettings.CameraRotationOffset.Roll : CurrentSettings.CameraRotationOffset.Roll;
			const float Speed = FMath::Max(0.0f, CurrentSettings.CameraAimDampingSpeed);
			const FRotator Smoothed = bForceSnap || Speed <= 0.0f ? LookRotation
				: FMath::RInterpTo(Camera->GetComponentRotation(), LookRotation, DeltaTime, Speed);
			Camera->SetWorldRotation(Smoothed);
		}
	}
	else if (CurrentSettings.AimMode == EGKitCameraAimMode::Controlled)
	{
		CurrentControlledCameraRotation.Pitch = FMath::Clamp(CurrentControlledCameraRotation.Pitch,
			FMath::Min(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch),
			FMath::Max(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch));
		Camera->SetWorldRotation(CurrentControlledCameraRotation.GetNormalized());
	}
	else
	{
		Camera->SetRelativeRotation(AuthoredRelativeRotation);
	}
	Camera->FieldOfView = FMath::Clamp(CurrentSettings.FieldOfView, 1.0f, 179.0f);
}

void UGKitCameraOperatorComponent::Evaluate(const float DeltaTime, const bool bForceSnap)
{
	if (!ResolveReferences()) return;
	if (!bForceSnap && !bSnapPending && LastEvaluatedFrame == GFrameCounter) return;
	LastEvaluatedFrame = GFrameCounter;
	ApplyProfile(DeltaTime, bForceSnap || bSnapPending);
	ApplyTrackingAndBoom(DeltaTime, bForceSnap || bSnapPending);
	ApplyCamera(DeltaTime, bForceSnap || bSnapPending);
	bSnapPending = false;
}

bool UGKitCameraOperatorComponent::SetTrackingSource(const EGKitCameraTrackingSlot Slot, AActor* TargetActor,
	USceneComponent* TargetComponent, const FName Socket, const FVector Point, const bool bSnap)
{
	if (!ResolveReferences()) return false;
	UGKitCameraTrackingComponent* Tracking = Slot == EGKitCameraTrackingSlot::CameraAnchor
		? CameraAnchor.Get() : AimTarget.Get();
	if (IsValid(TargetComponent)) Tracking->SetTargetComponent(TargetComponent, Socket, bSnap);
	else if (IsValid(TargetActor)) Tracking->SetTargetActor(TargetActor, bSnap);
	else if (!Point.ContainsNaN()) Tracking->SetWorldPoint(Point, bSnap);
	else return false;
	if (Slot == EGKitCameraTrackingSlot::CameraAnchor && SpringArm.IsValid())
		SpringArm->SetCollisionIgnoredActor(TargetActor ? TargetActor : (TargetComponent ? TargetComponent->GetOwner() : nullptr));
	bSnapPending |= bSnap;
	return true;
}

void UGKitCameraOperatorComponent::SetFollowTarget(AActor* NewTarget, AActor* PreviousTarget, const bool bSnap)
{
	if (!ResolveReferences()) return;
	const FVector FallbackPoint = IsValid(NewTarget) ? NewTarget->GetActorLocation()
		: (IsValid(GetOwner()) ? GetOwner()->GetActorLocation() : FVector::ZeroVector);
	if (IsValid(NewTarget)) CameraAnchor->SetTargetActor(NewTarget, bSnap);
	else CameraAnchor->SetWorldPoint(FallbackPoint, bSnap);
	if (AimTarget->TargetActor == PreviousTarget || !IsValid(AimTarget->TargetActor))
	{
		if (IsValid(NewTarget)) AimTarget->SetTargetActor(NewTarget, bSnap);
		else AimTarget->SetWorldPoint(FallbackPoint, bSnap);
	}
	if (bSnap) SnapEvaluation();
}

void UGKitCameraOperatorComponent::AddLookInput(const FVector2D DeltaDegrees)
{
	if (!ResolveReferences() || DeltaDegrees.ContainsNaN() || !CurrentSettings.bControlEnabled
		|| CurrentSettings.InputRouting == EGKitCameraInputRouting::None) return;
	if (CurrentSettings.InputRouting == EGKitCameraInputRouting::SpringArm)
	{
		CurrentOrbitRotation.Yaw = FRotator::NormalizeAxis(CurrentOrbitRotation.Yaw + DeltaDegrees.X);
		CurrentOrbitRotation.Pitch = FMath::Clamp(CurrentOrbitRotation.Pitch + DeltaDegrees.Y,
			FMath::Min(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch),
			FMath::Max(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch));
		if (FMath::Abs(CurrentSettings.MaximumYaw - CurrentSettings.MinimumYaw) < 359.0f)
			CurrentOrbitRotation.Yaw = FMath::Clamp(CurrentOrbitRotation.Yaw,
				FMath::Min(CurrentSettings.MinimumYaw, CurrentSettings.MaximumYaw),
				FMath::Max(CurrentSettings.MinimumYaw, CurrentSettings.MaximumYaw));
	}
	else
	{
		CurrentControlledCameraRotation.Yaw = FRotator::NormalizeAxis(CurrentControlledCameraRotation.Yaw + DeltaDegrees.X);
		CurrentControlledCameraRotation.Pitch = FMath::Clamp(CurrentControlledCameraRotation.Pitch + DeltaDegrees.Y,
			FMath::Min(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch),
			FMath::Max(CurrentSettings.MinimumPitch, CurrentSettings.MaximumPitch));
	}
	bSnapPending = false;
}

void UGKitCameraOperatorComponent::AddZoomInput(const float Axis)
{
	if (!FMath::IsFinite(Axis) || FMath::IsNearlyZero(Axis)) return;
	ZoomOffset = FMath::Clamp(ZoomOffset - Axis * ZoomUnitsPerInput, -1500.0f, 1500.0f);
}

void UGKitCameraOperatorComponent::SnapEvaluation()
{
	bSnapPending = true;
	LastEvaluatedFrame = MAX_uint64;
	if (CameraAnchor.IsValid()) CameraAnchor->SnapToTarget();
	if (AimTarget.IsValid()) AimTarget->SnapToTarget();
}

EGKitCameraControlPolicy UGKitCameraOperatorComponent::GetPawnRotationIntent() const
{
	const FGKitCameraPawnRotationPolicy& Policy = CurrentSettings.PawnRotationPolicy;
	if (Policy.bUseControllerRotationYaw || Policy.bUseControllerDesiredRotation)
		return EGKitCameraControlPolicy::CameraFacing;
	return Policy.bOrientRotationToMovement
		? EGKitCameraControlPolicy::MovementOriented
		: EGKitCameraControlPolicy::FreeLook;
}

UGKitTargetCameraSpringArmComponent* UGKitCameraOperatorComponent::GetCameraBoom() const
{
	return Cast<UGKitTargetCameraSpringArmComponent>(SpringArm.Get());
}

FGKitCameraPawnRotationPolicy UGKitCameraOperatorComponent::GetPawnRotationPolicy() const
{
	return CurrentSettings.PawnRotationPolicy;
}

bool UGKitCameraOperatorComponent::IsControlPolicyEnabled() const
{
	return CurrentSettings.bControlEnabled;
}

EGKitCameraControlPolicy UGKitCameraOperatorComponent::GetRequestedPawnRotationIntent() const
{
	const FGKitCameraPawnRotationPolicy Policy = GetRequestedPawnRotationPolicy();
	if (Policy.bUseControllerRotationYaw || Policy.bUseControllerDesiredRotation)
	{
		return EGKitCameraControlPolicy::CameraFacing;
	}
	return Policy.bOrientRotationToMovement
		? EGKitCameraControlPolicy::MovementOriented
		: EGKitCameraControlPolicy::FreeLook;
}

FGKitCameraPawnRotationPolicy UGKitCameraOperatorComponent::GetRequestedPawnRotationPolicy() const
{
	return bProfileInitialized ? TargetSettings.PawnRotationPolicy : CurrentSettings.PawnRotationPolicy;
}

float UGKitCameraOperatorComponent::GetRequestedPawnRotationInterpolationSpeed() const
{
	return bProfileInitialized ? TargetSettings.PawnRotationInterpolationSpeed : CurrentSettings.PawnRotationInterpolationSpeed;
}

bool UGKitCameraOperatorComponent::IsRequestedControlPolicyEnabled() const
{
	return bProfileInitialized ? TargetSettings.bControlEnabled : CurrentSettings.bControlEnabled;
}

EGKitCameraControlRotationSyncPolicy UGKitCameraOperatorComponent::GetControlRotationSyncPolicy() const
{
	if (!bProfileInitialized) return DefaultControlRotationSyncPolicy;
	// Ownership is discrete: the newly requested mode takes control immediately, while its camera settings blend.
	return TargetSettings.bControlEnabled
		? TargetSettings.ControlRotationSyncPolicy
		: EGKitCameraControlRotationSyncPolicy::Preserve;
}

FRotator UGKitCameraOperatorComponent::GetViewRotation() const
{
	if (CurrentSettings.AimMode == EGKitCameraAimMode::LookAt
		&& CurrentSettings.bAimingEnabled && CurrentSettings.bUseAimTarget && Camera.IsValid())
	{
		return Camera->GetComponentRotation();
	}
	if (CurrentSettings.InputRouting == EGKitCameraInputRouting::Camera
		|| CurrentSettings.AimMode == EGKitCameraAimMode::Controlled) return CurrentControlledCameraRotation;
	if (CurrentSettings.ArmRotationMode == EGKitArmRotationMode::Override)
		return (CurrentOrbitRotation.Quaternion() * AuthoredCameraRelativeTransform.GetRotation()
			* CurrentSettings.CameraRotationOffset.Quaternion()).Rotator().GetNormalized();
	return Camera.IsValid() ? Camera->GetComponentRotation() : CurrentOrbitRotation;
}

