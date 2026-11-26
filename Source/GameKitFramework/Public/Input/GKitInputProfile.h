#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GKitInputProfile.generated.h"

class UCommonUIInputData;
class UInputAction;
class UInputMappingContext;

/** Authored Enhanced Input and CommonInput defaults for a GKit project. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInputProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Contexts")
	TSoftObjectPtr<UInputMappingContext> GameplayMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Contexts")
	TSoftObjectPtr<UInputMappingContext> UIMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Contexts")
	TSoftObjectPtr<UInputMappingContext> LoadingMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Contexts")
	TSoftObjectPtr<UInputMappingContext> InspectMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Contexts")
	TSoftObjectPtr<UInputMappingContext> CinematicMappingContext;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Priorities")
	int32 GameplayMappingPriority = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Priorities")
	int32 UIMappingPriority = 10;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Priorities")
	int32 LoadingMappingPriority = 20;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Priorities")
	int32 InspectMappingPriority = 15;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Priorities")
	int32 CinematicMappingPriority = 30;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Movement")
	TSoftObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Movement")
	TSoftObjectPtr<UInputAction> LookAction;

	/** Optional camera zoom input; separate from InspectZoomAction because gameplay and inspection own different routes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera")
	TSoftObjectPtr<UInputAction> CameraZoomAction;

	/** Global fallback for new players and players without a saved Look override. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(ClampMin="0.01", ClampMax="3.0", Units="deg", DisplayName="Mouse Look Sensitivity", ToolTip="Degrees per raw mouse-count unit. A player's saved override takes precedence."))
	float MouseLookSensitivity = 0.12f;

	/** Global fallback for new players and players without a saved Look override. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(ClampMin="1.0", ClampMax="1000.0", Units="deg/s", DisplayName="Gamepad Look Sensitivity", ToolTip="Degrees per second at full stick deflection. A player's saved override takes precedence."))
	float GamepadLookSensitivity = 180.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(DisplayName="Invert Mouse X"))
	bool bInvertMouseLookX = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(DisplayName="Invert Mouse Y"))
	bool bInvertMouseLookY = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(DisplayName="Invert Gamepad X"))
	bool bInvertGamepadLookX = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Camera|Look", meta=(DisplayName="Invert Gamepad Y"))
	bool bInvertGamepadLookY = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Interaction")
	TSoftObjectPtr<UInputAction> PrimaryAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Interaction")
	TSoftObjectPtr<UInputAction> SecondaryAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Interaction")
	TSoftObjectPtr<UInputAction> CursorPrimaryAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Interaction")
	TSoftObjectPtr<UInputAction> CursorSecondaryAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|UI")
	TSoftObjectPtr<UInputAction> ConfirmAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|UI")
	TSoftObjectPtr<UInputAction> BackAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Inspect")
	TSoftObjectPtr<UInputAction> InspectRotateAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Inspect")
	TSoftObjectPtr<UInputAction> InspectZoomAction;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|Cinematic")
	TSoftObjectPtr<UInputAction> CinematicSkipAction;

	/** Blueprint child of UCommonUIInputData; it is referenced by Project CommonInput settings explicitly by the integrator. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input|CommonUI")
	TSoftClassPtr<UCommonUIInputData> CommonInputDataClass;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("GKitInputProfile"), GetFName());
	}
};
