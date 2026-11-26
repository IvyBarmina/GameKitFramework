#pragma once

#include "CoreMinimal.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "GKitInputUserSettings.generated.h"

/** Per-local-player Enhanced Input preferences that are saved by the engine's user-settings slot. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInputUserSettings : public UEnhancedInputUserSettings
{
	GENERATED_BODY()

public:
	/** Degrees per raw mouse-count unit. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	float MouseLookSensitivity = 0.12f;

	/** Degrees per second at full gamepad-stick deflection. Camera Director applies DeltaTime. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	float GamepadLookSensitivity = 180.0f;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bInvertMouseLookX = false;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bInvertMouseLookY = false;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bInvertGamepadLookX = false;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bInvertGamepadLookY = false;

	/** Distinguishes an explicit player value from defaults supplied by the active GKit Input Profile. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bHasLookSensitivityOverride = false;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Camera|Look")
	bool bHasLookInversionOverride = false;

	/** Called by the player's settings UI before the existing SaveSettings call. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Settings")
	void SetCameraLookSensitivity(float InMouseSensitivity, float InGamepadSensitivity);

	/** Called by the player's settings UI before the existing SaveSettings call. */
	UFUNCTION(BlueprintCallable, Category="GKit|Input|Settings")
	void SetCameraLookInversion(bool bInvertMouseX, bool bInvertMouseY,
		bool bInvertGamepadX, bool bInvertGamepadY);

	UFUNCTION(BlueprintCallable, Category="GKit|Input|Settings")
	void ResetCameraLookToProfileDefaults();
};
