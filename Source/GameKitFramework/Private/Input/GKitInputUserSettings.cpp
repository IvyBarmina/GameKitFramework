#include "Input/GKitInputUserSettings.h"

void UGKitInputUserSettings::SetCameraLookSensitivity(const float InMouseSensitivity, const float InGamepadSensitivity)
{
	MouseLookSensitivity = FMath::Clamp(FMath::IsFinite(InMouseSensitivity) ? InMouseSensitivity : 0.12f, 0.01f, 3.0f);
	GamepadLookSensitivity = FMath::Clamp(FMath::IsFinite(InGamepadSensitivity) ? InGamepadSensitivity : 180.0f, 1.0f, 1000.0f);
	bHasLookSensitivityOverride = true;
}

void UGKitInputUserSettings::SetCameraLookInversion(const bool bInvertMouseX, const bool bInvertMouseY,
	const bool bInvertGamepadX, const bool bInvertGamepadY)
{
	bInvertMouseLookX = bInvertMouseX;
	bInvertMouseLookY = bInvertMouseY;
	bInvertGamepadLookX = bInvertGamepadX;
	bInvertGamepadLookY = bInvertGamepadY;
	bHasLookInversionOverride = true;
}

void UGKitInputUserSettings::ResetCameraLookToProfileDefaults()
{
	bHasLookSensitivityOverride = false;
	bHasLookInversionOverride = false;
}
