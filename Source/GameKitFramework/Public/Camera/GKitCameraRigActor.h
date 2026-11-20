#pragma once

#include "CoreMinimal.h"
#include "Camera/GKitTargetCameraActor.h"
#include "GKitCameraRigActor.generated.h"

class UGKitCameraOperatorComponent;

/** Neutral camera source host. Spatial composition and lens are authored by its Blueprint child. */
UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitCameraRigActor : public AGKitTargetCameraActor
{
	GENERATED_BODY()

public:
	AGKitCameraRigActor(const FObjectInitializer& ObjectInitializer);

	virtual void SetTarget(AActor* NewTarget, bool bSnap = true) override;
	virtual void SnapToTarget() override;
	virtual void PrepareCameraSource(float DeltaTime) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Rig")
	UGKitCameraOperatorComponent* GetCameraOperator() const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

private:
	UGKitCameraOperatorComponent* ResolveCameraOperator(bool bLogFailure);

	UPROPERTY(Transient)
	TObjectPtr<UGKitCameraOperatorComponent> CameraOperator = nullptr;
};
