#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GKitCameraRigActor.generated.h"

/** Optional neutral actor host. The Director resolves Camera Operator and Camera components explicitly. */
UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitCameraRigActor : public AActor
{
	GENERATED_BODY()
public:
	AGKitCameraRigActor(const FObjectInitializer& ObjectInitializer);
};
