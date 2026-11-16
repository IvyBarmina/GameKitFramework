#include "Gameplay/Interaction/GKitInteractableComponent.h"

UGKitInteractableComponent::UGKitInteractableComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

FGKitInteractableSlotConfig& UGKitInteractableComponent::GetSlotConfig(const EGKitInteractionSlot Slot)
{
	return Slot == EGKitInteractionSlot::Secondary ? Secondary : Primary;
}

const FGKitInteractableSlotConfig& UGKitInteractableComponent::GetSlotConfig(const EGKitInteractionSlot Slot) const
{
	return Slot == EGKitInteractionSlot::Secondary ? Secondary : Primary;
}

FGKitInteractableSlotConfig& UGKitInteractableComponent::GetRemoteSlotConfig(const EGKitInteractionSlot Slot)
{
	return Slot == EGKitInteractionSlot::Secondary ? RemoteSecondary : RemotePrimary;
}

const FGKitInteractableSlotConfig& UGKitInteractableComponent::GetRemoteSlotConfig(const EGKitInteractionSlot Slot) const
{
	return Slot == EGKitInteractionSlot::Secondary ? RemoteSecondary : RemotePrimary;
}

void UGKitInteractableComponent::SetSlotAvailable(const EGKitInteractionSlot Slot, const bool bAvailable)
{
	GetSlotConfig(Slot).bAvailable = bAvailable;
}

bool UGKitInteractableComponent::IsSlotAvailable(const EGKitInteractionSlot Slot) const
{
	const FGKitInteractableSlotConfig& Config = GetSlotConfig(Slot);
	return Config.bEnabled && Config.bAvailable;
}

void UGKitInteractableComponent::SetRemoteSlotAvailable(const EGKitInteractionSlot Slot, const bool bAvailable)
{
	GetRemoteSlotConfig(Slot).bAvailable = bAvailable;
}

bool UGKitInteractableComponent::IsRemoteSlotAvailable(const EGKitInteractionSlot Slot) const
{
	const FGKitInteractableSlotConfig& Config = GetRemoteSlotConfig(Slot);
	return bRemote && Config.bEnabled && Config.bAvailable;
}

void UGKitInteractableComponent::GetInteractionProfile_Implementation(AActor*, FGKitInteractionProfile& OutProfile) const
{
	OutProfile.DisplayName = DisplayName;
	OutProfile.bFocus = bFocus;
	OutProfile.bHint = bHint;
	OutProfile.bRemote = bRemote;
	OutProfile.Proximity = FMath::Max(0.0f, Proximity);
	OutProfile.InteractionOrigin = InteractionOrigin;
	OutProfile.bHidePrompts = bHidePrompts;
}

void UGKitInteractableComponent::GetInteractionActions_Implementation(AActor*, TArray<FGKitInteractionAction>& OutActions) const
{
	const float RequiredRange = FMath::Max(0.0f, Proximity);
	const auto AppendAction = [&OutActions, RequiredRange](const EGKitInteractionSlot Slot, const FGKitInteractableSlotConfig& Config)
	{
		if (!Config.bEnabled)
		{
			return;
		}

		FGKitInteractionAction& Action = OutActions.AddDefaulted_GetRef();
		Action.Slot = Slot;
		Action.ActionTag = Config.ActionTag;
		Action.Label = Config.Label;
		Action.bAvailable = Config.bAvailable;
		Action.RequiredRange = RequiredRange;
	};

	AppendAction(EGKitInteractionSlot::Primary, Primary);
	AppendAction(EGKitInteractionSlot::Secondary, Secondary);
}

bool UGKitInteractableComponent::ExecuteInteraction_Implementation(AActor* Interactor, const EGKitInteractionSlot Slot)
{
	const FGKitInteractableSlotConfig& Config = GetSlotConfig(Slot);
	if (!Config.bEnabled || !Config.bAvailable || Proximity <= 0.0f)
	{
		return false;
	}

	FGKitInteractableRequestedSignature& Requested = Slot == EGKitInteractionSlot::Secondary
		? OnSecondaryRequested
		: OnPrimaryRequested;
	const bool bHasReceiver = Requested.IsBound();
	Requested.Broadcast(Interactor);
	return bHasReceiver;
}

void UGKitInteractableComponent::GetRemoteInteractionActions_Implementation(AActor*, TArray<FGKitInteractionAction>& OutActions) const
{
	if (!bRemote)
	{
		return;
	}

	const auto AppendAction = [&OutActions](const EGKitInteractionSlot Slot, const FGKitInteractableSlotConfig& Config)
	{
		if (!Config.bEnabled)
		{
			return;
		}

		FGKitInteractionAction& Action = OutActions.AddDefaulted_GetRef();
		Action.Slot = Slot;
		Action.ActionTag = Config.ActionTag;
		Action.Label = Config.Label;
		Action.bAvailable = Config.bAvailable;
		Action.RequiredRange = BIG_NUMBER;
	};

	AppendAction(EGKitInteractionSlot::Primary, RemotePrimary);
	AppendAction(EGKitInteractionSlot::Secondary, RemoteSecondary);
}

bool UGKitInteractableComponent::ExecuteRemoteInteraction_Implementation(AActor* Interactor, const EGKitInteractionSlot Slot)
{
	const FGKitInteractableSlotConfig& Config = GetRemoteSlotConfig(Slot);
	if (!bRemote || !Config.bEnabled || !Config.bAvailable)
	{
		return false;
	}

	FGKitInteractableRequestedSignature& Requested = Slot == EGKitInteractionSlot::Secondary
		? OnRemoteSecondaryRequested
		: OnRemotePrimaryRequested;
	const bool bHasReceiver = Requested.IsBound();
	Requested.Broadcast(Interactor);
	return bHasReceiver;
}

void UGKitInteractableComponent::NotifyInteractionFocusChanged_Implementation(AActor* Interactor, const bool bFocused)
{
	if (bFocused)
	{
		if (bFocus)
		{
			OnFocusGained.Broadcast(Interactor);
		}
		return;
	}

	// Focus can be disabled while already focused; the previous owner still receives its loss event.
	OnFocusLost.Broadcast(Interactor);
}

void UGKitInteractableComponent::NotifyInteractionHintChanged_Implementation(AActor* Interactor, const bool bHinted)
{
	if (bHinted)
	{
		if (bHint)
		{
			OnHintGained.Broadcast(Interactor);
		}
		return;
	}

	// Hint can be disabled while active; the previous owner must still receive its loss event.
	OnHintLost.Broadcast(Interactor);
}
