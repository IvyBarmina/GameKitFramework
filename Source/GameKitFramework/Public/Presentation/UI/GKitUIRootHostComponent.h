#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GKitUIRootHostComponent.generated.h"

class UGKitUIRootWidget;

UENUM(BlueprintType)
enum class EGKitUIRootMode : uint8
{
	Frontend,
	Game
};

/** Owns one UI Root instance for the owning local PlayerController. */
UCLASS(BlueprintType, ClassGroup=(GKit), meta=(BlueprintSpawnableComponent))
class GAMEKITFRAMEWORK_API UGKitUIRootHostComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGKitUIRootHostComponent();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root Host")
	bool SetUIRootOverride(TSubclassOf<UGKitUIRootWidget> RootClass);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root Host")
	void ClearUIRootOverride();

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root Host")
	bool EnsureUIRoot(EGKitUIRootMode Mode);

	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root Host")
	bool ReplaceUIRoot(EGKitUIRootMode Mode);

	UFUNCTION(BlueprintPure, Category="GKit|UI|Root Host")
	UGKitUIRootWidget* GetActiveUIRoot() const { return ActiveUIRoot; }

	/** Releases this world's Root and its authored layer registrations. Safe to call repeatedly. */
	UFUNCTION(BlueprintCallable, Category="GKit|UI|Root Host")
	void ReleaseUIRoot();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|UI|Root Host")
	TSubclassOf<UGKitUIRootWidget> UIRootClassOverride;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UGKitUIRootWidget> ActiveUIRoot = nullptr;
	EGKitUIRootMode ActiveMode = EGKitUIRootMode::Frontend;

	bool ResolveRootClass(EGKitUIRootMode Mode, TSubclassOf<UGKitUIRootWidget>& OutClass) const;
	APlayerController* GetLocalPlayerController() const;
	void ReleaseActiveUIRoot();
};
