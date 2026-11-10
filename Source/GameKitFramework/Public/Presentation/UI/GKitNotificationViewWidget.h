#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GKitNotificationViewWidget.generated.h"

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitNotificationRequest
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Notifications")
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Notifications", meta=(ClampMin="0.0", UIMin="0.0"))
	float DisplayTimeSeconds = 3.0f;
};

class UGKitNotificationViewWidget;
DECLARE_MULTICAST_DELEGATE_OneParam(FGKitNotificationViewFinishedSignature, UGKitNotificationViewWidget*);

/** Authored transient view for one notification. C++ owns lifecycle; Blueprint owns visuals and animations. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitNotificationViewWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintReadOnly, Category="GKit|UI|Notifications")
	FGKitNotificationRequest CurrentNotification;

	FGKitNotificationViewFinishedSignature OnPresentationFinished;

	void PresentNotification(const FGKitNotificationRequest& Request);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Notifications|Animation", meta=(DisplayName="Notify Show Animation Finished"))
	void NotifyShowAnimationFinished();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Notifications|Animation", meta=(DisplayName="Notify Hide Animation Finished"))
	void NotifyHideAnimationFinished();

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Notifications", meta=(DisplayName="Notification Data Changed"))
	void OnNotificationDataChanged(const FGKitNotificationRequest& Request);

	UFUNCTION(BlueprintNativeEvent, Category="GKit|UI|Notifications|Animation", meta=(DisplayName="Play Show Animation"))
	void PlayShowAnimation();
	virtual void PlayShowAnimation_Implementation();

	UFUNCTION(BlueprintNativeEvent, Category="GKit|UI|Notifications|Animation", meta=(DisplayName="Play Hide Animation"))
	void PlayHideAnimation();
	virtual void PlayHideAnimation_Implementation();

protected:
	virtual void NativeDestruct() override;

private:
	enum class EPresentationPhase : uint8 { Idle, Showing, Holding, Hiding };
	EPresentationPhase PresentationPhase = EPresentationPhase::Idle;
	FTimerHandle DisplayTimerHandle;
	void BeginHide();
	void ClearDisplayTimer();
};
