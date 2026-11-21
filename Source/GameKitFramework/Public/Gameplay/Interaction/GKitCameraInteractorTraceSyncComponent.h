#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Gameplay/Interaction/GKitInteractorProfile.h"
#include "GKitCameraInteractorTraceSyncComponent.generated.h"

class AController;
class APlayerController;
class APawn;
class AActor;
class UCameraComponent;
class AGKitCameraDirector;
class UGKitCameraContextDefinition;
class UGKitInteractorComponent;
class USceneComponent;

/** Optional Pawn adapter that keeps an authored component trace aligned with the active PlayerCameraManager POV. */
UCLASS(ClassGroup=(GKit), BlueprintType, meta=(BlueprintSpawnableComponent, DisplayName="GKit Camera Interactor Trace Sync"))
class GAMEKITFRAMEWORK_API UGKitCameraInteractorTraceSyncComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitCameraInteractorTraceSyncComponent();

	/** Optional explicit selector. If unset, exactly one Interactor on the Pawn is required. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera", meta=(UseComponentPicker, AllowedClasses="/Script/GameKitFramework.GKitInteractorComponent"))
	FComponentReference InteractorReference;

	/** During camera blends, use the final Director viewpoint instead of a component's pre-blend transform. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="GKit Camera")
	bool bUseFinalPlayerViewpoint = true;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<UGKitInteractorComponent> Interactor;
	TWeakObjectPtr<APawn> OwnerPawn;
	TWeakObjectPtr<APlayerController> BoundController;
	TWeakObjectPtr<AGKitCameraDirector> Director;
	bool bLifecycleBound = false;

	bool ResolveInteractor();
	void SyncControllerBinding();
	void BindController(APlayerController* Controller);
	void UnbindController();
	void ClearDirector();
	void RestoreTraceSource();

	UFUNCTION()
	void HandlePawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController);

	UFUNCTION()
	void HandlePawnRestarted(APawn* Pawn);

	UFUNCTION()
	void HandleActiveCameraSourceChanged(AActor* Source, UCameraComponent* Camera, UGKitCameraContextDefinition* Context);

	UFUNCTION()
	void HandleInteractorTraceConfigurationChanged();

	bool GetFinalPlayerViewpoint(FVector& OutLocation, FRotator& OutRotation) const;
};
