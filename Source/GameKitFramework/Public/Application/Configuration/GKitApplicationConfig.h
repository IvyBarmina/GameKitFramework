#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GKitApplicationConfig.generated.h"

class UUserWidget;
class UWorld;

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

	/** Main gameplay map. */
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

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("GKitApplicationConfig"), GetFName());
	}
};
