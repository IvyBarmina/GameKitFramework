#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "GKitPawnCameraSourceComponent.generated.h"

class UCameraComponent;

/** Optional Pawn-side camera declaration. Assign a CameraComponent from this Pawn's component hierarchy. */
UCLASS(BlueprintType, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent, DisplayName="GKit Pawn Camera Source"))
class GAMEKITFRAMEWORK_API UGKitPawnCameraSourceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitPawnCameraSourceComponent();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit|Camera", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.CameraComponent", DisplayName="Camera Component"))
	FComponentReference CameraComponent;

	UFUNCTION(BlueprintPure, Category="GKit|Camera")
	UCameraComponent* GetCameraComponent() const;
};
