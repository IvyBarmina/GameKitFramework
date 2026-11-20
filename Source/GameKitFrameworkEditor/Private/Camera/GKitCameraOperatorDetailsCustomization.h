#pragma once

#include "IDetailCustomization.h"

class UGKitCameraOperatorComponent;

/** Shows rig-local Blueprint SCS component references and the action for recapturing rig defaults. */
class FGKitCameraOperatorDetailsCustomization final : public IDetailCustomization
{
public:
	static TSharedRef<IDetailCustomization> MakeInstance();
	virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override;
};
