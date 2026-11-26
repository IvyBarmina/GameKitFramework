#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GKitCameraLookReceiver.generated.h"

UINTERFACE(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitCameraLookReceiver : public UInterface
{
	GENERATED_BODY()
};

/** Optional Pawn-side owner for routed look input when the camera is not driving Controller ControlRotation. */
class GAMEKITFRAMEWORK_API IGKitCameraLookReceiver
{
	GENERATED_BODY()

public:
	/** Receives the Router's sensitivity-adjusted angular delta once. It already includes frame DeltaTime for gamepad input. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Camera|Input",
		meta=(ToolTip="Receive one sensitivity-adjusted angular Look delta in degrees. Gamepad input already includes frame DeltaTime; do not scale it again."))
	void ReceiveCameraLook(FVector2D DeltaDegrees);
};
