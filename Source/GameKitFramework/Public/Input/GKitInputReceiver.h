#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GKitInputReceiver.generated.h"

UINTERFACE(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitInputReceiver : public UInterface
{
	GENERATED_BODY()
};

/** Optional receiver for Input Router's already-normalized camera input. */
class GAMEKITFRAMEWORK_API IGKitInputReceiver
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Input|Receiver",
		meta=(ToolTip="Receive one sensitivity-adjusted angular Look delta in degrees. Gamepad input already includes frame DeltaTime; do not scale it again."))
	void ReceiveLook(FVector2D DeltaDegrees);

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category="GKit|Input|Receiver",
		meta=(ToolTip="Receive one normalized Zoom axis value. Apply the value once; the Input Router does not scale Zoom by frame DeltaTime."))
	void ReceiveZoom(float Axis);
};
