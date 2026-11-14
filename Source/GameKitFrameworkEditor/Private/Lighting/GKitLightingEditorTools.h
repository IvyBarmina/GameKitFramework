#pragma once

#include "CoreMinimal.h"

class AActor;

enum class EGKitLightingType : uint8
{
	DirectionalLight,
	SkyLight,
	SkyAtmosphere,
	HeightFog,
	PostProcess
};

struct FGKitLightingPropertyValue
{
	FString Property;
	FString Current;
	FString Expected;
	FString CurrentTooltip;
	FString ExpectedTooltip;
	bool bMatches = true;
};

struct FGKitLightingActorStatus
{
	TArray<TWeakObjectPtr<AActor>> Candidates;
	TWeakObjectPtr<AActor> TargetActor;
	bool bAmbiguous = false;
	bool bTargetFromSelection = false;
	bool bCanCreate = false;
	FText StatusText;
	FText TargetLabel;
};

struct FGKitLightingOperationResult
{
	bool bSucceeded = false;
	bool bChanged = false;
	EGKitLightingType Type = EGKitLightingType::DirectionalLight;
	FString TargetActorLabel;
	int32 MatchCount = 0;
	int32 DifferenceCount = 0;
	TArray<FGKitLightingPropertyValue> Properties;
	FText Message;
};

class FGKitLightingEditorTools
{
public:
	static FGKitLightingActorStatus GetActorStatus(EGKitLightingType Type);
	static bool CanCheck(EGKitLightingType Type);
	static bool CanSetup(EGKitLightingType Type);
	static bool CanSelect(EGKitLightingType Type);
	static bool CanCreate(EGKitLightingType Type);
	static FGKitLightingOperationResult CheckSelected(EGKitLightingType Type);
	static FGKitLightingOperationResult SetupSelected(EGKitLightingType Type);
	static FGKitLightingOperationResult CreateActor(EGKitLightingType Type);
	static bool SelectActor(EGKitLightingType Type, AActor* SpecificActor = nullptr);
};
