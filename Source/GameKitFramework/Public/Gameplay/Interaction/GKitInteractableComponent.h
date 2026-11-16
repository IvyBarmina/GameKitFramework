#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "Gameplay/Interaction/GKitInteractable.h"
#include "GKitInteractableComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractableRequestedSignature, AActor*, Interactor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractableFocusSignature, AActor*, Interactor);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitInteractableHintSignature, AActor*, Interactor);

/** Reusable object-side interaction capability. Add it to an authored Actor Blueprint. */
UCLASS(ClassGroup=(GKit), BlueprintType, meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitInteractableComponent : public UActorComponent, public IGKitInteractable, public IGKitInteractableContext
{
	GENERATED_BODY()

public:
	UGKitInteractableComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact")
	FText DisplayName;

	/** Focus is presentation-only and does not enable an interaction action. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact")
	bool bFocus = true;

	/** Allows this object to receive Proximity Hint gained/lost events. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact")
	bool bHint = false;

	/** Enables the separate cursor-targeted Remote Primary/Secondary actions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact")
	bool bRemote = false;

	/** Object-authored ordinary interaction distance. Zero disables ordinary interaction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact", meta=(ClampMin="0.0"))
	float Proximity = 180.0f;

	/** Optional target-side distance origin selected from this Actor's SceneComponents. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact", meta=(UseComponentPicker, AllowedClasses="/Script/Engine.SceneComponent", DisplayName="Interaction Origin"))
	FComponentReference InteractionOrigin;

	/** Hides labels only; it does not disable Primary/Secondary actions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact")
	bool bHidePrompts = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Actions")
	FGKitInteractableSlotConfig Primary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Actions")
	FGKitInteractableSlotConfig Secondary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Remote", meta=(EditCondition="bRemote"))
	FGKitInteractableSlotConfig RemotePrimary;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Interact|Remote", meta=(EditCondition="bRemote"))
	FGKitInteractableSlotConfig RemoteSecondary;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableRequestedSignature OnPrimaryRequested;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableRequestedSignature OnSecondaryRequested;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableRequestedSignature OnRemotePrimaryRequested;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableRequestedSignature OnRemoteSecondaryRequested;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableFocusSignature OnFocusGained;

	UPROPERTY(BlueprintAssignable, Category="GKit|Interaction|Events")
	FGKitInteractableFocusSignature OnFocusLost;

	UPROPERTY(BlueprintAssignable, Category="Interact|Events")
	FGKitInteractableHintSignature OnHintGained;

	UPROPERTY(BlueprintAssignable, Category="Interact|Events")
	FGKitInteractableHintSignature OnHintLost;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction")
	void SetSlotAvailable(EGKitInteractionSlot Slot, bool bAvailable);

	UFUNCTION(BlueprintPure, Category="GKit|Interaction")
	bool IsSlotAvailable(EGKitInteractionSlot Slot) const;

	UFUNCTION(BlueprintCallable, Category="GKit|Interaction|Remote")
	void SetRemoteSlotAvailable(EGKitInteractionSlot Slot, bool bAvailable);

	UFUNCTION(BlueprintPure, Category="GKit|Interaction|Remote")
	bool IsRemoteSlotAvailable(EGKitInteractionSlot Slot) const;

	virtual void GetInteractionProfile_Implementation(AActor* Interactor, FGKitInteractionProfile& OutProfile) const override;
	virtual void GetInteractionActions_Implementation(AActor* Interactor, TArray<FGKitInteractionAction>& OutActions) const override;
	virtual bool ExecuteInteraction_Implementation(AActor* Interactor, EGKitInteractionSlot Slot) override;
	virtual void GetRemoteInteractionActions_Implementation(AActor* Interactor, TArray<FGKitInteractionAction>& OutActions) const override;
	virtual bool ExecuteRemoteInteraction_Implementation(AActor* Interactor, EGKitInteractionSlot Slot) override;
	virtual void NotifyInteractionFocusChanged_Implementation(AActor* Interactor, bool bFocused) override;
	virtual void NotifyInteractionHintChanged_Implementation(AActor* Interactor, bool bHinted) override;

private:
	FGKitInteractableSlotConfig& GetSlotConfig(EGKitInteractionSlot Slot);
	const FGKitInteractableSlotConfig& GetSlotConfig(EGKitInteractionSlot Slot) const;
	FGKitInteractableSlotConfig& GetRemoteSlotConfig(EGKitInteractionSlot Slot);
	const FGKitInteractableSlotConfig& GetRemoteSlotConfig(EGKitInteractionSlot Slot) const;
};
