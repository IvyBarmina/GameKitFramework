#pragma once

#include "CoreMinimal.h"
#include "GKitCameraTypes.generated.h"

UENUM(BlueprintType)
enum class EGKitCameraMode : uint8
{
	None,
	Scene,
	Follow,
	Orbit
};

UENUM(BlueprintType)
enum class EGKitCinematicEndReason : uint8
{
	Finished,
	Skipped,
	Cancelled,
	Interrupted
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitTemporaryCameraPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bBlockGameplayInput = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bBlockUIInput = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Policy")
	bool bHideGameplayHUD = false;
};

USTRUCT(BlueprintType)
struct GAMEKITFRAMEWORK_API FGKitCinematicInputPolicy
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bBlockGameplayInput = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bBlockUIInput = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bHideGameplayHUD = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="GKit|Camera|Cinematic")
	bool bSkippable = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FGKitCinematicEnded, EGKitCinematicEndReason, Reason);
