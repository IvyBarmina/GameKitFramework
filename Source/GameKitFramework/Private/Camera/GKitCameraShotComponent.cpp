#include "Camera/GKitCameraShotComponent.h"

#include "Camera/GKitCameraDirector.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraShotComponent, Log, All);

namespace
{
	APlayerController* ResolveShotController(UWorld* World, AActor* Owner, APlayerController* ExplicitController, bool& bAmbiguous)
	{
		bAmbiguous = false;
		if (IsValid(ExplicitController))
		{
			return ExplicitController->IsLocalController() && ExplicitController->GetWorld() == World
				? ExplicitController : nullptr;
		}
		if (APawn* OwnerPawn = Cast<APawn>(Owner))
		{
			if (APlayerController* PawnController = Cast<APlayerController>(OwnerPawn->GetController());
				IsValid(PawnController) && PawnController->IsLocalController() && PawnController->GetWorld() == World)
			{
				return PawnController;
			}
		}
		APlayerController* UniqueLocalController = nullptr;
		int32 LocalControllerCount = 0;
		if (World)
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* Candidate = It->Get();
				if (IsValid(Candidate) && Candidate->IsLocalController())
				{
					UniqueLocalController = Candidate;
					++LocalControllerCount;
				}
			}
		}
		bAmbiguous = LocalControllerCount > 1;
		return LocalControllerCount == 1 ? UniqueLocalController : nullptr;
	}
}

FGuid UGKitCameraShotComponent::Play(APlayerController* PlayerController)
{
	if (IsPlaying()) return ActiveHandle;
	if (ActiveHandle.IsValid())
	{
		RemoveDirectorBindings(ActiveDirector.Get());
		ActiveDirector.Reset();
		ActiveHandle.Invalidate();
	}
	UWorld* World = GetWorld();
	bool bAmbiguousController = false;
	PlayerController = ResolveShotController(World, GetOwner(), PlayerController, bAmbiguousController);
	if (!IsValid(PlayerController))
	{
		UE_LOG(LogGKitCameraShotComponent, Warning,
			TEXT("Camera Shot Component on %s could not resolve a local PlayerController%s."),
			*GetNameSafe(GetOwner()), bAmbiguousController ? TEXT(" because multiple local controllers are present") : TEXT(""));
		return FGuid();
	}
	AGKitCameraDirector* Director = Cast<AGKitCameraDirector>(PlayerController->PlayerCameraManager);
	if (!IsValid(Director))
	{
		UE_LOG(LogGKitCameraShotComponent, Warning,
			TEXT("Camera Shot Component on %s requires a local PlayerController using GKit Camera Director."), *GetNameSafe(GetOwner()));
		return FGuid();
	}

	FGKitCameraShotOptions Options;
	Options.CameraSource = bUseOwnerAsSource ? GetOwner() : CameraSource.Get();
	Options.CameraComponent = CameraComponent;
	Options.RigClass = RigClass;
	Options.Activation = Activation;
	Options.EntryTransition = EntryTransition;
	Options.ExitTransition = ExitTransition;
	Options.HoldDuration = HoldDuration;
	Options.bHoldUntilReleased = bHoldUntilReleased;
	Options.ReturnMode = ReturnMode;

	const FGuid NewHandle = Director->PlayCameraShot(Options);
	if (!NewHandle.IsValid()) return FGuid();
	ActiveDirector = Director;
	ActiveHandle = NewHandle;
	Director->OnCameraShotActivated.AddUniqueDynamic(this, &ThisClass::HandleDirectorShotActivated);
	Director->OnCameraShotEnded.AddUniqueDynamic(this, &ThisClass::HandleDirectorShotEnded);
	return NewHandle;
}

bool UGKitCameraShotComponent::Stop()
{
	if (!ActiveHandle.IsValid() || !ActiveDirector.IsValid()) return false;
	return ActiveDirector->StopCameraShot(ActiveHandle);
}

bool UGKitCameraShotComponent::IsPlaying() const
{
	return ActiveHandle.IsValid() && ActiveDirector.IsValid()
		&& ActiveDirector->IsCameraRequestRegistered(ActiveHandle);
}

void UGKitCameraShotComponent::RemoveDirectorBindings(AGKitCameraDirector* Director)
{
	if (!IsValid(Director)) return;
	Director->OnCameraShotActivated.RemoveDynamic(this, &ThisClass::HandleDirectorShotActivated);
	Director->OnCameraShotEnded.RemoveDynamic(this, &ThisClass::HandleDirectorShotEnded);
}

void UGKitCameraShotComponent::HandleDirectorShotActivated(const FGuid Handle)
{
	if (Handle == ActiveHandle) OnActivated.Broadcast(Handle);
}

void UGKitCameraShotComponent::HandleDirectorShotEnded(const FGuid Handle, const EGKitCameraShotEndReason Reason)
{
	if (Handle != ActiveHandle) return;
	AGKitCameraDirector* Director = ActiveDirector.Get();
	RemoveDirectorBindings(Director);
	ActiveHandle.Invalidate();
	ActiveDirector.Reset();
	OnEnded.Broadcast(Handle, Reason);
}

void UGKitCameraShotComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	AGKitCameraDirector* Director = ActiveDirector.Get();
	const FGuid Handle = ActiveHandle;
	RemoveDirectorBindings(Director);
	ActiveHandle.Invalidate();
	ActiveDirector.Reset();
	if (IsValid(Director) && Handle.IsValid()) Director->StopCameraShot(Handle);
	Super::EndPlay(EndPlayReason);
}
