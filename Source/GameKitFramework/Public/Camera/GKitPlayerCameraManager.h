#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "GKitPlayerCameraManager.generated.h"

class UCameraComponent;

UCLASS(Blueprintable)
class GAMEKITFRAMEWORK_API AGKitPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	AGKitPlayerCameraManager(const FObjectInitializer& ObjectInitializer);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="GKit|Camera|Transitions")
	FViewTargetTransitionParams DefaultViewTransition;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void ApplyViewTarget(AActor* Source, int64 Revision, const FViewTargetTransitionParams& Transition);

	/** Registers an Actor as a camera source; an explicit component is used when a Pawn owns multiple cameras. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	bool RegisterCameraSource(AActor* SourceActor, UCameraComponent* CameraComponent = nullptr);

	/** Removes an inactive camera source from this LocalPlayer's registry. */
	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	bool UnregisterCameraSource(AActor* SourceActor);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraSourceRegistered(AActor* SourceActor) const;

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void BeginExternalCameraControl(int64 Revision);

	UFUNCTION(BlueprintCallable, Category="GKit|Camera|Manager")
	void InvalidateViewTarget(int64 Revision);

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraViewReady(int64 Revision) const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	bool IsCameraTransitionComplete(int64 Revision) const;

	UFUNCTION(BlueprintPure, Category="GKit|Camera|Manager")
	FString GetReadinessDiagnostic(int64 Revision) const;

protected:
	virtual void DoUpdateCamera(float DeltaTime) override;
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	TMap<TWeakObjectPtr<AActor>, TWeakObjectPtr<UCameraComponent>> RegisteredCameraSources;
	TWeakObjectPtr<AActor> ExpectedViewTarget;
	int64 ExpectedRevision = INDEX_NONE;
	int64 EvaluatedRevision = INDEX_NONE;
	bool bExternalCameraControl = false;
	bool bHasValidPOV = false;

	UFUNCTION()
	void HandleCameraSourceEndPlay(AActor* Actor, EEndPlayReason::Type EndPlayReason);
};
