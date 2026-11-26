#pragma once

#include "Camera/GKitCameraTypes.h"

class UObject;

/** Stateless camera helpers shared by Director source requests. */
namespace GKitCameraUtils
{
	bool MakeTargetFromObject(const UObject* Object, FGKitCameraTarget& OutTarget);
}
