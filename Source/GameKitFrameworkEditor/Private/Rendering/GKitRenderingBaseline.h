#pragma once

#include "CoreMinimal.h"

struct FGKitRenderingBaselineResult
{
	bool bSucceeded = false;
	FString Message;
};

/** Applies the plugin-owned rendering templates to the project's default config files on explicit request. */
class FGKitRenderingBaseline
{
public:
	static FGKitRenderingBaselineResult Apply();
};
