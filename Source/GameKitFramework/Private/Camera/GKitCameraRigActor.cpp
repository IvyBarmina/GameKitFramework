#include "Camera/GKitCameraRigActor.h"

#include "Camera/CameraComponent.h"
#include "Camera/GKitCameraOperatorComponent.h"
#include "Camera/GKitCameraTrackingComponent.h"
#include "Components/ActorComponent.h"

AGKitCameraRigActor::AGKitCameraRigActor(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;
}

void AGKitCameraRigActor::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ResolveCameraOperator(false);
}

void AGKitCameraRigActor::BeginPlay()
{
	Super::BeginPlay();
	if (UGKitCameraOperatorComponent* Operator = ResolveCameraOperator(true))
	{
		Operator->SetFollowTarget(GetTarget(), nullptr, true);
		Operator->Evaluate(0.0f, true);
	}
}

UGKitCameraOperatorComponent* AGKitCameraRigActor::ResolveCameraOperator(const bool bLogFailure)
{
	if (IsValid(CameraOperator) && CameraOperator->GetOwner() == this)
	{
		return CameraOperator;
	}

	TArray<UActorComponent*> Operators;
	GetComponents(UGKitCameraOperatorComponent::StaticClass(), Operators);
	CameraOperator = Operators.Num() == 1 ? Cast<UGKitCameraOperatorComponent>(Operators[0]) : nullptr;
	if (!IsValid(CameraOperator) || !CameraOperator->ResolveReferences())
	{
		CameraOperator = nullptr;
		if (bLogFailure)
		{
			UE_LOG(LogTemp, Error, TEXT("%s requires exactly one Camera Operator with explicit component references."), *GetName());
		}
		return nullptr;
	}
	return CameraOperator;
}

UGKitCameraOperatorComponent* AGKitCameraRigActor::GetCameraOperator() const
{
	return const_cast<ThisClass*>(this)->ResolveCameraOperator(false);
}

void AGKitCameraRigActor::SetTarget(AActor* NewTarget, const bool bSnap)
{
	AActor* PreviousTarget = GetTarget();
	Super::SetTarget(NewTarget, bSnap);
	if (UGKitCameraOperatorComponent* Operator = ResolveCameraOperator(false)) Operator->SetFollowTarget(NewTarget, PreviousTarget, bSnap);
}

void AGKitCameraRigActor::SnapToTarget()
{
	if (UGKitCameraOperatorComponent* Operator = ResolveCameraOperator(false)) Operator->SnapEvaluation();
}

void AGKitCameraRigActor::PrepareCameraSource(const float DeltaTime)
{
	if (UGKitCameraOperatorComponent* Operator = ResolveCameraOperator(false)) Operator->Evaluate(DeltaTime);
}

void AGKitCameraRigActor::CalcCamera(const float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (UGKitCameraOperatorComponent* Operator = ResolveCameraOperator(false))
	{
		if (UCameraComponent* AuthoredCamera = Operator->GetCamera())
		{
			AuthoredCamera->GetCameraView(DeltaTime, OutResult);
			return;
		}
	}
	Super::CalcCamera(DeltaTime, OutResult);
}
