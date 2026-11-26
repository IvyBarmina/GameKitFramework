#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GKitCameraConstraintsComposerComponent.generated.h"

class UCameraComponent;
class UCanvas;

/** Optional screen-space aim solver. The Camera Operator evaluates it after base rotation and before publishing the final Camera Component orientation. It does not move the Anchor or tracked source. */
UCLASS(ClassGroup=Camera, BlueprintType, Blueprintable, meta=(BlueprintSpawnableComponent, DisplayName="Camera Constraints Composer", ToolTip="Optional Operator-evaluated screen-space framing correction. It adjusts only the final Camera Component rotation and requires an Aim Target."))
class GAMEKITFRAMEWORK_API UGKitCameraConstraintsComposerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraConstraintsComposerComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition", meta=(DisplayName="Desired Screen Position", ClampMin="0.0", ClampMax="1.0", ToolTip="Desired normalized screen location for the Operator's Aim Target. (0,0) is top-left, (1,1) is bottom-right. Composer evaluation adjusts only final Camera Component aim when the target leaves the allowed region."))
	FVector2D ScreenPosition = FVector2D(0.5, 0.5);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition", meta=(DisplayName="Dead Zone Half Size", ClampMin="0.0", ClampMax="0.5", ToolTip="Normalized half-width and half-height around Desired Screen Position. The Operator's Composer leaves final aim unchanged while the projected Aim Target remains inside this dead zone."))
	FVector2D DeadZone = FVector2D(0.025, 0.025);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition", meta=(DisplayName="Allowed Minimum", ClampMin="0.0", ClampMax="1.0", ToolTip="Top-left normalized corner of the allowed region. During Operator evaluation the Composer adjusts final Camera aim to keep the projected Aim Target within this screen-space boundary."))
	FVector2D AllowedMinimum = FVector2D(0.05, 0.05);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition", meta=(DisplayName="Allowed Maximum", ClampMin="0.0", ClampMax="1.0", ToolTip="Bottom-right normalized corner of the allowed screen region used by the Operator's Composer evaluation."))
	FVector2D AllowedMaximum = FVector2D(0.95, 0.95);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Composition", meta=(DisplayName="Angular Damping Speed", ClampMin="0.0", ToolTip="Exponential angular response speed used by the Operator when composing the final Camera Component rotation. Zero applies a required correction immediately."))
	float AngularDampingSpeed = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit Camera|Debug", meta=(DisplayName="Draw Composer", ToolTip="Draw the allowed region, dead zone, desired screen point, and projected Aim Target as thin canvas lines when ShowDebug Camera is active. This is display-only."))
	bool bDrawDebug = false;

	bool SetScreenPosition(FVector2D NormalizedPosition);
	bool ComposeAim(const FVector& CameraLocation, const FQuat& BaseRotation, const FVector& FocusLocation,
		const UCameraComponent* Camera, float DeltaTime, bool bSnap, FQuat& OutRotation);
	/** Draws the allowed rectangle, dead zone, desired point and projected Aim Target on a ShowDebug Camera canvas. */
	void DrawDebugOverlay(UCanvas* Canvas, const UCameraComponent* Camera, const FVector& AimTargetLocation) const;
	void ResetComposition();
	FQuat GetResolvedCompositionRotation() const { return ResolvedRotation; }
	bool IsCompositionInitialized() const { return bInitialized; }
	void RestoreCompositionState(const FQuat& Rotation, bool bWasInitialized);

private:
	void WarnOnce(FName Key, const TCHAR* Message) const;
	mutable TSet<FName> EmittedWarnings;
	FQuat ResolvedRotation = FQuat::Identity;
	bool bInitialized = false;
};

