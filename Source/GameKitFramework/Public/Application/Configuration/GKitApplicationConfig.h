#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GKitApplicationConfig.generated.h"

class UUserWidget;
class UWorld;
class UGKitScreenRegistry;
class UGKitLoadingPresentationWidget;
class UGKitInputProfile;

UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitApplicationConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Entry map for the project's frontend application. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Application")
	TSoftObjectPtr<UWorld> FrontendMap;

	/** Scene shown while the requested destination map is loading. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Application|Loading")
	TSoftObjectPtr<UWorld> LoadingMap;

	/** Starting map for New Game. Explicit travel may target any gameplay map. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Application")
	TSoftObjectPtr<UWorld> DefaultGameMap;

	/** Replaceable root widget for the frontend. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation")
	TSoftClassPtr<UUserWidget> FrontendUIRootClass;

	/** Replaceable root widget for gameplay. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation", meta=(DisplayPriority="1"))
	TSoftClassPtr<UUserWidget> GameUIRootClass;

	/** Full-viewport transition overlay widget. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Application|Loading")
	TSoftClassPtr<UUserWidget> TransitionOverlayClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Application|Loading")
	TSoftClassPtr<UGKitLoadingPresentationWidget> LoadingPresentationClass;

	/** Authored route table for CommonUI Window and Modal screens. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|UI Flow")
	TSoftObjectPtr<UGKitScreenRegistry> ScreenRegistry;

	/** Optional Enhanced Input and CommonInput defaults consumed by the future Input Router. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Input")
	TSoftObjectPtr<UGKitInputProfile> DefaultInputProfile;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("GKitApplicationConfig"), GetFName());
	}
};
