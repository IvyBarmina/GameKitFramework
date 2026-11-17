#include "Camera/GKitPawnCameraSourceComponent.h"

#include "Camera/CameraComponent.h"
#include "GameFramework/Actor.h"

UGKitPawnCameraSourceComponent::UGKitPawnCameraSourceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UCameraComponent* UGKitPawnCameraSourceComponent::GetCameraComponent() const
{
	AActor* Owner = GetOwner();
	UCameraComponent* Camera = Owner ? Cast<UCameraComponent>(CameraComponent.GetComponent(Owner)) : nullptr;
	return IsValid(Camera) && Camera->GetWorld() == GetWorld() ? Camera : nullptr;
}
