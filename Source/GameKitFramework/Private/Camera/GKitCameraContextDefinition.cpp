#include "Camera/GKitCameraContextDefinition.h"

#include "Camera/GKitCameraOperatorComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "GameFramework/Actor.h"

TArray<FName> UGKitCameraContextDefinition::GetAvailableModesForRigClass(
	TSubclassOf<AActor> RigClass)
{
	TArray<FName> Result;
	Result.Add(TEXT("Default"));
	if (!RigClass)
	{
		return Result;
	}

	const AActor* RigDefaults = RigClass->GetDefaultObject<AActor>();
	if (!IsValid(RigDefaults))
	{
		return Result;
	}

	TArray<UGKitCameraOperatorComponent*> Operators;
	RigDefaults->GetComponents<UGKitCameraOperatorComponent>(Operators);

	UBlueprintGeneratedClass* ActualBlueprintClass = Cast<UBlueprintGeneratedClass>(RigClass.Get());
	for (UClass* CurrentClass = RigClass.Get(); CurrentClass; CurrentClass = CurrentClass->GetSuperClass())
	{
		UBlueprintGeneratedClass* BlueprintClass = Cast<UBlueprintGeneratedClass>(CurrentClass);
		if (!BlueprintClass || !BlueprintClass->SimpleConstructionScript) continue;

		for (USCS_Node* Node : BlueprintClass->SimpleConstructionScript->GetAllNodes())
		{
			UActorComponent* Template = Node && ActualBlueprintClass
				? Node->GetActualComponentTemplate(ActualBlueprintClass)
				: (Node ? Node->ComponentTemplate.Get() : nullptr);
			if (UGKitCameraOperatorComponent* Operator = Cast<UGKitCameraOperatorComponent>(Template))
			{
				Operators.AddUnique(Operator);
			}
		}
	}

	if (Operators.Num() != 1 || !IsValid(Operators[0]))
	{
		return Result;
	}

	for (const FGKitCameraOperatorProfile& Profile : Operators[0]->Profiles)
	{
		if (!Profile.ModeId.IsNone())
		{
			Result.AddUnique(Profile.ModeId);
		}
	}
	return Result;
}

TArray<FString> UGKitCameraContextDefinition::GetAvailableModeOptions() const
{
	TArray<FString> Result;
	for (const FName Mode : GetAvailableModesForRigClass(DefaultRigClass))
	{
		Result.Add(Mode.ToString());
	}
	return Result;
}

FViewTargetTransitionParams UGKitCameraContextDefinition::MakeTransition() const
{
	FViewTargetTransitionParams Result;
	Result.BlendTime = BlendTime;
	Result.BlendFunction = BlendFunction;
	Result.BlendExp = BlendExponent;
	Result.bLockOutgoing = bLockOutgoing;
	return Result;
}
