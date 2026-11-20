#include "Camera/GKitCameraOperatorProfileCustomization.h"

#include "Camera/GKitCameraTypes.h"
#include "IDetailChildrenBuilder.h"
#include "DetailWidgetRow.h"
#include "PropertyHandle.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GKitCameraOperatorProfileCustomization"

TSharedRef<IPropertyTypeCustomization> FGKitCameraOperatorProfileCustomization::MakeInstance()
{
	return MakeShared<FGKitCameraOperatorProfileCustomization>();
}

void FGKitCameraOperatorProfileCustomization::CustomizeHeader(TSharedRef<IPropertyHandle> PropertyHandle,
	FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils&)
{
	ModeIdHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, ModeId));
	const TSharedPtr<IPropertyHandle> CapturedModeIdHandle = ModeIdHandle;
	HeaderRow.NameContent()
	[
		SNew(STextBlock)
		.Text_Lambda([CapturedModeIdHandle]()
		{
			FName ModeId = NAME_None;
			if (CapturedModeIdHandle.IsValid() && CapturedModeIdHandle->GetValue(ModeId) == FPropertyAccess::Success && !ModeId.IsNone())
			{
				return FText::FromName(ModeId);
			}
			return LOCTEXT("UnnamedMode", "Camera Mode");
		})
		.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
	]
	.ValueContent()
	.MinDesiredWidth(80.0f)
	[
		SNullWidget::NullWidget
	];
}

void FGKitCameraOperatorProfileCustomization::CustomizeChildren(TSharedRef<IPropertyHandle> PropertyHandle,
	IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils&)
{
	static const FName Properties[] =
	{
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, ModeId),
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, AnchorTracking),
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, SpringArm),
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, Aiming),
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, Camera),
		GET_MEMBER_NAME_CHECKED(FGKitCameraOperatorProfile, Control)
	};
	for (const FName PropertyName : Properties)
	{
		if (TSharedPtr<IPropertyHandle> ChildHandle = PropertyHandle->GetChildHandle(PropertyName); ChildHandle.IsValid())
		{
			ChildBuilder.AddProperty(ChildHandle.ToSharedRef());
		}
	}
}

#undef LOCTEXT_NAMESPACE
