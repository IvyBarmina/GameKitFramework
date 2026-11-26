#include "Camera/GKitCameraRigActor.h"

AGKitCameraRigActor::AGKitCameraRigActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
}
