#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GKitLoadingPresentationWidget.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitLoadingPresentationReady);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitManualContinueRequested);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FGKitLoadingDepartureFinished);

/** Displays loading state and emits user/presentation requests. It never owns travel or application phases. */
UCLASS(BlueprintType, Blueprintable)
class GAMEKITFRAMEWORK_API UGKitLoadingPresentationWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void BeginLoadingPresentation();

	/** Updates the loading-ready state displayed to the player. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void SetDestinationReady(bool bReady);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Loading")
	bool IsDestinationReady() const { return bDestinationReady; }

	/** Updates package progress in the range 0..100, or -1 when progress is indeterminate. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void SetDestinationPackageProgress(float Progress);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Loading")
	float GetDestinationPackageProgress() const { return DestinationPackageProgress; }

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void SetLoadingStatus(const FText& Status);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Loading")
	FText GetLoadingStatus() const { return LoadingStatus; }

	/** Emits a continue request only while the destination is ready and departure has not started. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading", meta=(DisplayName="Request Manual Continue"))
	bool RequestManualContinue();

	/** Policy for the future application lifecycle owner; this widget does not trigger automatic travel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Loading")
	bool bAutoContinueWhenReady = false;

	/** Ends the presentation and asks Blueprint to play its departure animation. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void RequestDeparture();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Loading")
	void CompleteDepartureAnimation();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Loading|Tips")
	TArray<FText> Tips;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Loading|Tips", meta=(ClampMin="1.0"))
	float TipIntervalSeconds = 8.0f;

	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Loading")
	FGKitLoadingPresentationReady OnLoadingPresentationReady;

	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Loading")
	FGKitManualContinueRequested OnManualContinueRequested;

	UPROPERTY(BlueprintAssignable, Category="GKit|UI|Loading")
	FGKitLoadingDepartureFinished OnDepartureFinished;

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Loading|Tips")
	void LoadingTipChanged(const FText& Tip, int32 TipIndex);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Loading")
	void LoadingReadinessChanged(bool bReady);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Loading")
	void DestinationPackageProgressChanged(float Progress);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Loading")
	void LoadingStatusChanged(const FText& Status);

	UFUNCTION(BlueprintImplementableEvent, Category="GKit|UI|Loading")
	void DepartureAnimationRequested();

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

private:
	FTimerHandle TipTimer;
	int32 CurrentTipIndex = INDEX_NONE;
	bool bStarted = false;
	bool bDeparturePending = false;
	bool bDestinationReady = false;
	float DestinationPackageProgress = -1.0f;
	FText LoadingStatus;

	void AdvanceTip();
};
