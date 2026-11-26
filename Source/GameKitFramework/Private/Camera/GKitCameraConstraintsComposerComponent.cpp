#include "Camera/GKitCameraConstraintsComposerComponent.h"

#include "Camera/CameraComponent.h"
#include "CanvasItem.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/Canvas.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogGKitCameraComposer, Log, All);

UGKitCameraConstraintsComposerComponent::UGKitCameraConstraintsComposerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UGKitCameraConstraintsComposerComponent::SetScreenPosition(const FVector2D NormalizedPosition)
{
	if (NormalizedPosition.ContainsNaN()) return false;
	ScreenPosition = FVector2D(FMath::Clamp(NormalizedPosition.X, 0.0, 1.0),
		FMath::Clamp(NormalizedPosition.Y, 0.0, 1.0));
	return true;
}

void UGKitCameraConstraintsComposerComponent::WarnOnce(const FName Key, const TCHAR* Message) const
{
	if (EmittedWarnings.Contains(Key)) return;
	EmittedWarnings.Add(Key);
	UE_LOG(LogGKitCameraComposer, Warning, TEXT("%s on %s (%s)."), Message, *GetNameSafe(GetOwner()), *GetNameSafe(this));
}

bool UGKitCameraConstraintsComposerComponent::ComposeAim(const FVector& CameraLocation, const FQuat& BaseRotation,
	const FVector& FocusLocation, const UCameraComponent* Camera, const float DeltaTime, const bool bSnap, FQuat& OutRotation)
{
	OutRotation = BaseRotation;
	if (!IsValid(Camera) || CameraLocation.ContainsNaN() || FocusLocation.ContainsNaN() || BaseRotation.ContainsNaN()) return false;
	if (Camera->ProjectionMode == ECameraProjectionMode::Orthographic)
	{
		WarnOnce(TEXT("Orthographic"), TEXT("Constraints Composer does not reframe orthographic projections; authored aim is retained"));
		return false;
	}
	const FVector ToFocus = FocusLocation - CameraLocation;
	const float Distance = ToFocus.Size();
	if (!FMath::IsFinite(Distance) || Distance < 1.0f)
	{
		WarnOnce(TEXT("FocusTooClose"), TEXT("Constraints Composer skipped a focus point that is too close to the camera"));
		return false;
	}
	const FVector FocusDirection = ToFocus / Distance;
	const FVector CameraLocalDirection = BaseRotation.Inverse().RotateVector(FocusDirection);
	if (CameraLocalDirection.X <= KINDA_SMALL_NUMBER)
		WarnOnce(TEXT("BehindCamera"), TEXT("Constraints Composer will turn toward a focus point behind the camera using the configured screen target"));
	float Aspect = Camera->AspectRatio;
	if (!Camera->bConstrainAspectRatio)
	{
		if (GEngine && GEngine->GameViewport)
		{
			FVector2D ViewportSize;
			GEngine->GameViewport->GetViewportSize(ViewportSize);
			if (ViewportSize.X > 0.0 && ViewportSize.Y > 0.0) Aspect = static_cast<float>(ViewportSize.X / ViewportSize.Y);
		}
	}
	if (!FMath::IsFinite(Aspect) || Aspect <= KINDA_SMALL_NUMBER)
	{
		WarnOnce(TEXT("Aspect"), TEXT("Constraints Composer requires a valid camera aspect ratio"));
		return false;
	}
	const float HorizontalFov = FMath::DegreesToRadians(FMath::Clamp(Camera->FieldOfView, 1.0f, 179.0f));
	const float TanHorizontal = FMath::Tan(HorizontalFov * 0.5f);
	const float TanVertical = TanHorizontal / Aspect;
	if (!FMath::IsFinite(TanHorizontal) || !FMath::IsFinite(TanVertical) || TanHorizontal <= 0.0f || TanVertical <= 0.0f)
	{
		WarnOnce(TEXT("Fov"), TEXT("Constraints Composer skipped invalid camera FOV data"));
		return false;
	}
	const FVector2D CurrentUV(
		0.5 * (CameraLocalDirection.Y / (CameraLocalDirection.X * TanHorizontal) + 1.0),
		0.5 * (1.0 - CameraLocalDirection.Z / (CameraLocalDirection.X * TanVertical)));
	FVector2D MinUV(FMath::Clamp(AllowedMinimum.X, 0.0, 1.0), FMath::Clamp(AllowedMinimum.Y, 0.0, 1.0));
	FVector2D MaxUV(FMath::Clamp(AllowedMaximum.X, 0.0, 1.0), FMath::Clamp(AllowedMaximum.Y, 0.0, 1.0));
	if (MinUV.X > MaxUV.X || MinUV.Y > MaxUV.Y)
	{
		WarnOnce(TEXT("ViewportRect"), TEXT("Constraints Composer has an inverted allowed viewport rectangle"));
		return false;
	}
	const FVector2D DesiredUV(FMath::Clamp(ScreenPosition.X, MinUV.X, MaxUV.X),
		FMath::Clamp(ScreenPosition.Y, MinUV.Y, MaxUV.Y));
	if (!CurrentUV.ContainsNaN()
		&& FMath::Abs(CurrentUV.X - DesiredUV.X) <= FMath::Max(0.0, DeadZone.X)
		&& FMath::Abs(CurrentUV.Y - DesiredUV.Y) <= FMath::Max(0.0, DeadZone.Y)
		&& CurrentUV.X >= MinUV.X && CurrentUV.X <= MaxUV.X
		&& CurrentUV.Y >= MinUV.Y && CurrentUV.Y <= MaxUV.Y)
	{
		ResolvedRotation = BaseRotation;
		bInitialized = true;
		OutRotation = BaseRotation;
		return true;
	}
	const FVector CameraRay(1.0f,
		static_cast<float>((DesiredUV.X * 2.0 - 1.0) * TanHorizontal),
		static_cast<float>((1.0 - DesiredUV.Y * 2.0) * TanVertical));
	const FVector WorldRay = BaseRotation.RotateVector(CameraRay.GetSafeNormal());
	FQuat DesiredRotation = (FQuat::FindBetweenNormals(WorldRay.GetSafeNormal(), FocusDirection) * BaseRotation).GetNormalized();
	if (DeltaTime <= 0.0f && bInitialized && !bSnap)
	{
		// A zero-time evaluation may update the desired target, but it must not
		// turn an ordinary smooth update into an implicit snap.
		OutRotation = ResolvedRotation;
		return true;
	}
	if (bSnap || !bInitialized || AngularDampingSpeed <= 0.0f)
	{
		ResolvedRotation = DesiredRotation;
	}
	else
	{
		const float Alpha = 1.0f - FMath::Exp(-FMath::Max(0.0f, AngularDampingSpeed) * DeltaTime);
		ResolvedRotation = FQuat::Slerp(ResolvedRotation, DesiredRotation, FMath::Clamp(Alpha, 0.0f, 1.0f)).GetNormalized();
	}
	bInitialized = true;
	OutRotation = ResolvedRotation;
	return true;
}

void UGKitCameraConstraintsComposerComponent::DrawDebugOverlay(UCanvas* Canvas,
	const UCameraComponent* Camera, const FVector& AimTargetLocation) const
{
	if (!bDrawDebug || !IsValid(Canvas) || Canvas->SizeX <= 0 || Canvas->SizeY <= 0) return;
	const FVector2D CanvasSize(static_cast<float>(Canvas->SizeX), static_cast<float>(Canvas->SizeY));
	const auto ToCanvas = [&CanvasSize](const FVector2D& UV)
	{
		return FVector2D(UV.X * CanvasSize.X, UV.Y * CanvasSize.Y);
	};
	const auto DrawRect = [Canvas, &ToCanvas](const FVector2D& MinUV, const FVector2D& MaxUV, const FLinearColor& Color)
	{
		const FVector2D Min = ToCanvas(MinUV);
		const FVector2D Max = ToCanvas(MaxUV);
		DrawDebugCanvas2DLine(Canvas, FVector2D(Min.X, Min.Y), FVector2D(Max.X, Min.Y), Color, 1.0f);
		DrawDebugCanvas2DLine(Canvas, FVector2D(Max.X, Min.Y), FVector2D(Max.X, Max.Y), Color, 1.0f);
		DrawDebugCanvas2DLine(Canvas, FVector2D(Max.X, Max.Y), FVector2D(Min.X, Max.Y), Color, 1.0f);
		DrawDebugCanvas2DLine(Canvas, FVector2D(Min.X, Max.Y), FVector2D(Min.X, Min.Y), Color, 1.0f);
	};

	const FVector2D AllowedMin(FMath::Clamp(AllowedMinimum.X, 0.0, 1.0), FMath::Clamp(AllowedMinimum.Y, 0.0, 1.0));
	const FVector2D AllowedMax(FMath::Clamp(AllowedMaximum.X, 0.0, 1.0), FMath::Clamp(AllowedMaximum.Y, 0.0, 1.0));
	if (AllowedMin.X > AllowedMax.X || AllowedMin.Y > AllowedMax.Y) return;
	const FVector2D DesiredUV(FMath::Clamp(ScreenPosition.X, AllowedMin.X, AllowedMax.X),
		FMath::Clamp(ScreenPosition.Y, AllowedMin.Y, AllowedMax.Y));
	const FVector2D DeadMin(FMath::Clamp(DesiredUV.X - FMath::Max(0.0, DeadZone.X), 0.0, 1.0),
		FMath::Clamp(DesiredUV.Y - FMath::Max(0.0, DeadZone.Y), 0.0, 1.0));
	const FVector2D DeadMax(FMath::Clamp(DesiredUV.X + FMath::Max(0.0, DeadZone.X), 0.0, 1.0),
		FMath::Clamp(DesiredUV.Y + FMath::Max(0.0, DeadZone.Y), 0.0, 1.0));

	DrawRect(AllowedMin, AllowedMax, FLinearColor(0.1f, 1.0f, 0.25f, 0.9f));
	DrawRect(DeadMin, DeadMax, FLinearColor(1.0f, 0.8f, 0.05f, 0.95f));
	const FVector2D DesiredPoint = ToCanvas(DesiredUV);
	const FLinearColor DesiredPointColor(0.0f, 1.0f, 1.0f, 1.0f);
	DrawDebugCanvas2DLine(Canvas, DesiredPoint + FVector2D(-9.0f, 0.0f), DesiredPoint + FVector2D(9.0f, 0.0f), DesiredPointColor, 2.0f);
	DrawDebugCanvas2DLine(Canvas, DesiredPoint + FVector2D(0.0f, -9.0f), DesiredPoint + FVector2D(0.0f, 9.0f), DesiredPointColor, 2.0f);

	if (IsValid(Camera) && !AimTargetLocation.ContainsNaN()
		&& FVector::DotProduct(Camera->GetForwardVector(), AimTargetLocation - Camera->GetComponentLocation()) > 0.0f)
	{
		const FVector Projected = Canvas->Project(AimTargetLocation);
		if (FMath::IsFinite(Projected.X) && FMath::IsFinite(Projected.Y)
			&& Projected.X >= 0.0f && Projected.X <= CanvasSize.X
			&& Projected.Y >= 0.0f && Projected.Y <= CanvasSize.Y)
		{
			DrawDebugCanvas2DCircle(Canvas, FVector2D(Projected.X, Projected.Y), 8.0f, 16, FLinearColor(1.0f, 0.2f, 0.9f), 2.0f);
		}
	}

	if (GEngine && GEngine->GetSmallFont())
	{
		FCanvasTextItem Legend(FVector2D(CanvasSize.X - 330.0f, 18.0f),
			FText::FromString(TEXT("Composer: Allowed / Dead Zone / Desired / Aim Target")),
			GEngine->GetSmallFont(), FLinearColor::White);
		Legend.EnableShadow(FLinearColor::Black);
		Canvas->DrawItem(Legend);
	}
}

void UGKitCameraConstraintsComposerComponent::ResetComposition()
{
	bInitialized = false;
	EmittedWarnings.Reset();
}

void UGKitCameraConstraintsComposerComponent::RestoreCompositionState(const FQuat& Rotation, const bool bWasInitialized)
{
	if (Rotation.ContainsNaN()) return;
	ResolvedRotation = Rotation.GetNormalized();
	bInitialized = bWasInitialized;
}
