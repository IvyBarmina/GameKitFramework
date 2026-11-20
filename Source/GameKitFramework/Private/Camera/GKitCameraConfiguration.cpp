#include "Camera/GKitCameraConfiguration.h"

UGKitCameraContextDefinition* UGKitCameraConfiguration::FindContext(
	UGKitCameraContextDefinition* Context, bool& bOutAmbiguous) const
{
	bOutAmbiguous = false;
	if (!IsValid(Context)) return nullptr;

	UGKitCameraContextDefinition* Match = nullptr;
	for (const TObjectPtr<UGKitCameraContextDefinition>& Entry : Contexts)
	{
		if (Entry != Context) continue;
		if (Match)
		{
			bOutAmbiguous = true;
			return nullptr;
		}
		Match = Entry.Get();
	}
	return Match;
}
