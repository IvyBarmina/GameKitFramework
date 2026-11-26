#include "Camera/GKitCameraUtils.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"

bool GKitCameraUtils::MakeTargetFromObject(const UObject* Object, FGKitCameraTarget& OutTarget)
{
	OutTarget = FGKitCameraTarget();
	if (const USceneComponent* Component = Cast<USceneComponent>(Object))
	{
		if (!IsValid(Component) || !IsValid(Component->GetOwner())) return false;
		OutTarget.Actor = Component->GetOwner();
		OutTarget.Component = const_cast<USceneComponent*>(Component);
		return true;
	}
	if (const AActor* Actor = Cast<AActor>(Object))
	{
		if (!IsValid(Actor)) return false;
		OutTarget.Actor = const_cast<AActor*>(Actor);
		return true;
	}
	return false;
}
