#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Presentation/UI/GKitWindowWidget.h"
#include "GKitScreenRegistry.generated.h"

/** Authored route and the single source of its stack layer and effective input policy. */
USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitScreenRoute
{
	GENERATED_BODY()

	/** Optional label shown for this entry in the Routes list; it does not affect route lookup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI Routers", meta=(DisplayName="Display Name"))
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI Routers", meta=(Categories="UI"))
	FGameplayTag Route;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI Routers")
	TSoftClassPtr<UGKitWindowWidget> WindowClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI Routers")
	EGKitUIFlowLayer FlowLayer = EGKitUIFlowLayer::Window;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="UI Routers")
	FGKitUIFlowPolicy FlowPolicy;
};

/** Project-authored table of semantic Window/Modal routes. */
UCLASS(BlueprintType)
class GAMEKITFRAMEWORK_API UGKitScreenRegistry : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="UI Routers", meta=(TitleProperty="DisplayName"))
	TArray<FGKitScreenRoute> Routes;

	/** Finds the last matching authored entry; duplicate route tags therefore retain CG's last-wins behavior. */
	UFUNCTION(BlueprintCallable, Category="UI Routers")
	bool FindRoute(FGameplayTag Route, FGKitScreenRoute& OutRoute) const;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent) override;

private:
	void PopulateUnsetDisplayNames();
#endif
};
