#pragma once

#include "IPropertyTypeCustomization.h"
#include "Widgets/Input/SComboBox.h"

class IPropertyHandle;
class UGKitCameraContextDefinition;
class AActor;

class FGKitPawnCameraContextOverrideCustomization final : public IPropertyTypeCustomization
{
public:
	static TSharedRef<IPropertyTypeCustomization> MakeInstance();

	virtual void CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow,
		IPropertyTypeCustomizationUtils& CustomizationUtils) override;
	virtual void CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder,
		IPropertyTypeCustomizationUtils& CustomizationUtils) override;

private:
	using FModeOption = TSharedPtr<FName>;

	void RefreshModeOptions();
	FName GetSelectedMode() const;
	TSubclassOf<AActor> GetSelectedRigClass() const;
	TSharedRef<SWidget> GenerateModeWidget(FModeOption Option) const;
	void HandleModeSelected(FModeOption Option, ESelectInfo::Type SelectInfo);

	TSharedPtr<IPropertyHandle> ContextHandle;
	TSharedPtr<IPropertyHandle> RigClassHandle;
	TSharedPtr<IPropertyHandle> ModeHandle;
	TSharedPtr<SComboBox<FModeOption>> ModeComboBox;
	TArray<FModeOption> ModeOptions;
};
