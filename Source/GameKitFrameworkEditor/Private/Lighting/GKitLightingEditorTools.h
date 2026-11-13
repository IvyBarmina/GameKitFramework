#pragma once

#include "CoreMinimal.h"

class AActor;

enum class EGKitLightingType : uint8
{
	DirectionalLight,
	SkyLight,
	SkyAtmosphere,
	HeightFog,
	PostProcess
};

struct FGKitLightingOperationResult
{
	bool bSucceeded = false;
	bool bChanged = false;
	FText Message;
};

class FGKitLightingEditorTools
{
public:
	static int32 GetSelectedActorCount();
	static AActor* GetSingleSelectedActor();
	static bool CanOperateOnSelection(EGKitLightingType Type);
	static FText GetSelectionStatus();
	static FGKitLightingOperationResult CheckSelected(EGKitLightingType Type);
	static FGKitLightingOperationResult SetupSelected(EGKitLightingType Type);
};
