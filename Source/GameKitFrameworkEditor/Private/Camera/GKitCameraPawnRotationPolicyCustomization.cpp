#include "Camera/GKitCameraPawnRotationPolicyCustomization.h"

#include "Camera/GKitCameraTypes.h"
#include "DetailWidgetRow.h"
#include "IDetailChildrenBuilder.h"
#include "PropertyHandle.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "GKitCameraPawnRotationPolicyCustomization"

TSharedRef<IPropertyTypeCustomization> FGKitCameraPawnRotationPolicyCustomization::MakeInstance()
{
	return MakeShared<FGKitCameraPawnRotationPolicyCustomization>();
}

void FGKitCameraPawnRotationPolicyCustomization::CustomizeHeader(
	TSharedRef<IPropertyHandle> PropertyHandle, FDetailWidgetRow& HeaderRow, IPropertyTypeCustomizationUtils&)
{
	IdHandle = PropertyHandle->GetChildHandle(GET_MEMBER_NAME_CHECKED(FGKitCameraPawnRotationPolicy, ID));
	const TSharedPtr<IPropertyHandle> CapturedId = IdHandle;
	HeaderRow.NameContent()
	[
		SNew(STextBlock)
		.Text_Lambda([CapturedId]()
		{
			FName Id = NAME_None;
			if (CapturedId.IsValid() && CapturedId->GetValue(Id) == FPropertyAccess::Success && !Id.IsNone())
			{
				return FText::FromName(Id);
			}
			return LOCTEXT("UnnamedPolicy", "None");
		})
		.Font(IPropertyTypeCustomizationUtils::GetRegularFont())
	]
	.ValueContent()
	.MinDesiredWidth(80.0f)
	[
		SNullWidget::NullWidget
	];
}

void FGKitCameraPawnRotationPolicyCustomization::CustomizeChildren(
	TSharedRef<IPropertyHandle> PropertyHandle, IDetailChildrenBuilder& ChildBuilder, IPropertyTypeCustomizationUtils&)
{
	static const FName Properties[] =
	{
		GET_MEMBER_NAME_CHECKED(FGKitCameraPawnRotationPolicy, ID),
		GET_MEMBER_NAME_CHECKED(FGKitCameraPawnRotationPolicy, bUseControllerRotationYaw),
		GET_MEMBER_NAME_CHECKED(FGKitCameraPawnRotationPolicy, bOrientRotationToMovement),
		GET_MEMBER_NAME_CHECKED(FGKitCameraPawnRotationPolicy, bUseControllerDesiredRotation)
	};
	for (const FName PropertyName : Properties)
	{
		if (TSharedPtr<IPropertyHandle> Child = PropertyHandle->GetChildHandle(PropertyName); Child.IsValid())
		{
			ChildBuilder.AddProperty(Child.ToSharedRef());
		}
	}
}

#undef LOCTEXT_NAMESPACE
