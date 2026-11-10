#include "Presentation/UI/GKitScreenRegistry.h"

bool UGKitScreenRegistry::FindRoute(const FGameplayTag Route, FGKitScreenRoute& OutRoute) const
{
	OutRoute = FGKitScreenRoute();
	if (!Route.IsValid())
	{
		return false;
	}

	for (int32 Index = Routes.Num() - 1; Index >= 0; --Index)
	{
		if (Routes[Index].Route == Route)
		{
			OutRoute = Routes[Index];
			return true;
		}
	}

	return false;
}

#if WITH_EDITOR
void UGKitScreenRegistry::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	PopulateUnsetDisplayNames();
	Super::PostEditChangeProperty(PropertyChangedEvent);
}

void UGKitScreenRegistry::PostEditChangeChainProperty(FPropertyChangedChainEvent& PropertyChangedEvent)
{
	PopulateUnsetDisplayNames();
	Super::PostEditChangeChainProperty(PropertyChangedEvent);
}

void UGKitScreenRegistry::PopulateUnsetDisplayNames()
{
	for (FGKitScreenRoute& ScreenRoute : Routes)
	{
		if (ScreenRoute.DisplayName.IsEmpty() && ScreenRoute.Route.IsValid())
		{
			ScreenRoute.DisplayName = ScreenRoute.Route.ToString().Replace(TEXT("."), TEXT("-"));
		}
	}
}
#endif
